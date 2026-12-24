'use strict';
/* The way from outside on the LuCI page: what it writes and what it shows. */
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

const read = name => fs.readFileSync(path.join(__dirname, '../openwrt/kahaf-admin/files/luci', name), 'utf8');
String.prototype.format = function(...all) { return this.replace(/%[sd]/g, () => String(all.shift())); };
const id = '0123456789abcdef';

function module(firewall) {
	const config = { firewall: { lan: { '.type': 'zone', name: 'lan' }, ...firewall }, kahaf: { main: { '.type': 'service' } } };
	const uci = {
		sections: (name, type) => Object.entries(config[name]).filter(one => one[1]['.type'] === type).map(one => ({ ...one[1], '.name': one[0] })),
		get: (name, section) => config[name][section] === undefined ? null : config[name][section],
		add: (name, type, section) => { assert(!config[name][section]); config[name][section] = { '.type': type }; },
		remove: (name, section) => { delete config[name][section]; },
		set: (name, section, option, value) => { config[name][section][option] = value; }
	};
	return { config, page: new Function('baseclass', 'uci', 'ui', '_', 'E', read('remote.js'))({ extend: one => one }, uci, {}, text => text, () => null) };
}

{
	const { config, page } = module();
	assert.equal(page.refusal(), null);
	for (const bad of [ '', null, id.slice(1), id + '0', 'g'.repeat(16), '8056c2e21c000001' ])
		assert.equal(page.number(bad), null, String(bad));
	assert.equal(page.number(' ' + id.toUpperCase() + '\n'), id);
	page.stage(id);
	const want = {
		zone: { '.type': 'zone', name: 'kremote', device: [ 'ztkahaf' ], input: 'REJECT', output: 'ACCEPT', forward: 'REJECT' },
		rule: { '.type': 'rule', name: 'Kahaf-Panel-ZeroTier', src: 'kremote', proto: 'tcp', family: 'ipv4', dest_port: '8443', target: 'ACCEPT' }
	};
	assert.deepEqual([ config.firewall.kahaf_remote, config.firewall.kahaf_remote_panel ], [ want.zone, want.rule ]);
	assert.deepEqual(config.kahaf.main, { '.type': 'service', remote_luci: '0', remote_network: id, remote: '1' });
	// A second time, after somebody opened the zone by hand.
	config.firewall.kahaf_remote.input = 'ACCEPT';
	config.firewall.kahaf_remote.masq = '1';
	// LuCI was open in the old network. It is not in the next one.
	config.firewall.kahaf_remote_luci = { '.type': 'rule', dest_port: '8444' };
	config.firewall.kahaf_remote_customers = { '.type': 'rule', dest: 'kcustomer' };
	config.kahaf.main.remote_luci = '1';
	assert.equal(page.refusal(), null);
	page.stage(id);
	assert.deepEqual(config.firewall.kahaf_remote, want.zone);
	assert.equal(Object.keys(config.firewall).length, 3);
	assert.equal(config.kahaf.main.remote_luci, '0');
}
// Another zone that would open LuCI and SSH to the same device.
for (const device of [ 'ztkahaf', [ 'eth9', 'zt+' ], 'zt*', '+' ])
	assert.match(module({ mine: { '.type': 'zone', name: 'vpn', device } }).page.refusal(), /zone vpn/);
for (const device of [ 'ztabcdef12', [ 'wg0' ], 'eth+' ])
	assert.equal(module({ mine: { '.type': 'zone', name: 'vpn', device } }).page.refusal(), null);
assert(module({ mine: { '.type': 'zone', name: 'kremote' } }).page.refusal());

// The last line of the page, step by step.
function line(options, state, busy, row = 5) {
	const main = { address: '10.23.1.1', remote: '1', remote_network: id, remote_address: '10.99.0.1', ...options };
	const page = new Function('form', 'poll', 'rpc', 'uci', 'ui', 'view', 'customers', 'outside', '_', 'E', 'L', 'window', read('setup.js'))(
		{}, {}, { declare: () => () => null }, { get: (config, section, option) => option ? main[option] : main }, { createHandlerFn: () => null },
		{ extend: one => one }, { exists: () => true }, {}, text => text, (name, attributes, children) => ({ name, attributes, children }), { url: String }, { location: { protocol: 'https:' } });
	const text = [], buttons = [], links = [];
	const walk = one => {
		if (Array.isArray(one)) return one.forEach(inner => {
			// LuCI would show such a list as "[object HTMLButtonElement], ,...".
			assert(!Array.isArray(inner), 'a list inside a list of children');
			walk(inner);
		});
		if (typeof one === 'string') return void text.push(one);
		if (!one) return;
		if (one.name === 'button') return void buttons.push(one.children + (one.attributes.disabled ? ' (off)' : ''));
		if (one.name === 'a') links.push(one.attributes.href);
		walk(one.children);
	};
	const rows = [];
	page.place = { replaceChildren: (...all) => rows.push(...all) };
	// Through the whole page, as LuCI gets it.
	page.draw({ clock: true, window: busy ? 'open' : '', ...state });
	walk(rows.find(one => String(one.children[0].children).startsWith(row + '. ')).children[1]);
	return { text: text.join(''), buttons, links };
}
const cert = { address: '10.99.0.1', valid: true, fingerprint: 'AA:BB', until: 1893456000 };
const up = { installed: true, joined: true, node: 'a1b2c3d4e5', address: '10.99.0.1' };
assert.deepEqual(line({ remote: '0' }, { tunnel: up }).buttons, [ 'Set up' ]);
assert.deepEqual(line({ remote_network: undefined }, {}).buttons, [ 'Set up' ]);
assert.match(line({}, { tunnel: { installed: false } }).text, /zerotier is not installed/);
assert.deepEqual(line({}, { tunnel: { installed: true } }).buttons, [ 'Connect', 'Change', 'Turn off' ]);
assert.deepEqual(line({}, { tunnel: { installed: true } }, true).buttons, [ 'Connect (off)', 'Change (off)', 'Turn off (off)' ]);
const waiting = line({}, { tunnel: { ...up, address: '' } });
assert(waiting.text.endsWith('a1b2c3d4e5'));
assert.deepEqual(waiting.buttons, [ 'Turn off' ]);
for (const [ options, one ] of [ [ {}, undefined ], [ {}, { ...cert, valid: false } ], [ {}, { ...cert, address: '10.99.0.2' } ], [ { remote_address: '10.99.0.2' }, cert ] ]) {
	const early = line(options, { tunnel: up, remote_certificate: one });
	assert.deepEqual([ early.buttons, early.links ], [ [ 'Create certificate', 'Turn off' ], [] ]);
}
const done = line({}, { tunnel: up, remote_certificate: cert, remote: true });
assert.match(done.text, /^Running at https:\/\/10\.99\.0\.1:8443\/Valid until .* 2030\. The router renews it by itself 45 days before\. SHA-256 fingerprint:AA:BB $/);
assert.deepEqual({ ...done, text: '' }, { text: '', buttons: [ 'Renew certificate', 'Turn off' ], links: [ 'https://10.99.0.1:8443/' ] });
assert.match(line({}, { tunnel: up, remote_certificate: cert }).text, /^Not running yet/);

// LuCI from outside: its own line, closed until every condition is there.
const ready = { tunnel: up, remote_certificate: cert, remote: true, luci: { on: false, serving: false, password: true } };
const luci = (state, busy) => line({}, { ...ready, ...state }, busy, 6);
assert.match(luci({}).text, /^Off\. .*HTTPS only\. $/);
assert.deepEqual(luci({}).buttons, [ 'Open LuCI from outside' ]);
for (const [ state, why ] of [ [ { remote: false }, /Finish line 5/ ], [ { luci: { on: false, password: false } }, /no password yet/ ], [ { luci: undefined }, /no password yet/ ] ]) {
	assert.match(luci(state).text, why);
	assert.deepEqual(luci(state).buttons, [ 'Open LuCI from outside (off)' ]);
}
assert.deepEqual(luci({}, true).buttons, [ 'Open LuCI from outside (off)' ]);
// Turning it off is always possible.
for (const busy of [ false, true ]) for (const remote of [ false, true ]) {
	const open = luci({ remote, luci: { on: true, serving: true, password: true } }, busy);
	assert.deepEqual([ open.buttons, open.links ], [ [ 'Turn off' ], [ 'https://10.99.0.1:8444/' ] ]);
}
assert.match(luci({ luci: { on: true, serving: false, password: true } }).text, /Not running yet/);
console.log('LuCI panel from outside: network number, one closed zone with one rule, other zones and every step passed.');
