'use strict';
/* What the LuCI page would write for a customer network. A small stand-in
 * plays LuCI's uci module, so this shows the settings, not the real router. */
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { TextEncoder } = require('node:util');

const source = fs.readFileSync(path.join(__dirname, '../openwrt/kahaf-admin/files/luci/customer.js'), 'utf8');
String.prototype.format = function(...all) { return this.replace(/%[sd]/g, () => String(all.shift())); };

function router(change) {
	const config = {
		kahaf: { main: { '.type': 'service' } },
		network: {
			loopback: { '.type': 'interface', ipaddr: '127.0.0.1', netmask: '255.0.0.0' },
			cfg1: { '.type': 'device', name: 'br-lan', type: 'bridge', ports: [ 'lan1', 'lan2', 'lan3', 'lan4' ] },
			lan: { '.type': 'interface', device: 'br-lan', proto: 'static', ipaddr: [ '192.168.1.1/24' ] },
			wan: { '.type': 'interface', device: 'wan', proto: 'dhcp' }
		},
		dhcp: { lan: { '.type': 'dhcp', interface: 'lan' } },
		firewall: { cfg1: { '.type': 'zone', name: 'lan', network: [ 'lan' ] }, cfg2: { '.type': 'zone', name: 'wan', network: [ 'wan' ], masq: '1' } },
		wireless: {
			radio0: { '.type': 'wifi-device', band: '2g' }, radio1: { '.type': 'wifi-device', band: '5g', disabled: '1' },
			default_radio0: { '.type': 'wifi-iface', device: 'radio0', network: 'lan', mode: 'ap', ssid: 'Home', encryption: 'sae-mixed' },
			default_radio1: { '.type': 'wifi-iface', device: 'radio1', network: 'lan', mode: 'ap', ssid: 'OpenWrt', encryption: 'none' }
		}
	};
	if (change)
		change(config);
	const before = structuredClone(config);
	const uci = {
		sections: (name, type) => Object.entries(config[name] || {}).filter(one => one[1]['.type'] === type).map(one => ({ ...one[1], '.name': one[0] })),
		get: (name, section, option) => {
			const found = (config[name] || {})[section];
			return found === undefined ? null : option === undefined ? found : found[option] === undefined ? null : found[option];
		},
		add: (name, type, section) => {
			assert(config[name] && config[name][section] === undefined, 'a section is made once');
			config[name][section] = { '.type': type };
		},
		set: (name, section, option, value) => {
			assert(config[name][section] && value != null && value !== '' && value.length !== 0, `${name}.${section}.${option}`);
			config[name][section][option] = value;
		},
		unset: (name, section, option) => { delete config[name][section][option]; }
	};
	const page = new Function('baseclass', 'uci', 'ui', '_', 'E', 'TextEncoder', source)(
		{ extend: one => one }, uci, {}, text => text, () => null, TextEncoder);
	return { config, before, page };
}

{
	// Another router that answers first must not keep this one from giving out addresses.
	const { config, page } = router();
	page.stage({ ports: page.ports().slice(0, 1), address: '10.66.0.1', ssid: '' });
	assert.equal(config.dhcp.kahaf_customer.force, '1');
}

{
	// Both ways to write a list, a VLAN, an interface without a device and no zone at all.
	const zone = config => config.firewall.cfg2;
	const outside = change => router(change).page.outside();
	assert.deepEqual(outside(c => { zone(c).network = 'wan wan6'; c.network.wan.device = 'wan.35'; c.network.wan6 = { '.type': 'interface', device: '@wan' }; }), [ 'wan.35', '@wan' ]);
	assert.deepEqual(outside(c => { delete c.network.wan.device; }), []);
	assert.deepEqual(outside(c => { delete c.firewall.cfg2; }), []);
}
const seen = [ { address: '192.168.1.1', device: 'br-lan' } ];
{
	const { config, before, page } = router();
	assert.equal(page.refusal(), null);
	assert.equal(page.vacant(seen), '10.66.0.1');
	assert.deepEqual(page.outside(), [ 'wan' ]);
	const all = page.ports();
	assert.deepEqual(all.map(one => one.port), [ 'lan1', 'lan2', 'lan3', 'lan4' ]);
	const choice = { address: '10.66.0.1', ports: [ all[1], all[2] ], ssid: "Kahaf 'গ্রাহক'", key: 'a b"c\'d$1' };
	assert.equal(page.check(choice, all), null);
	page.stage(choice);
	assert.deepEqual(config.network.cfg1, { ...before.network.cfg1, ports: [ 'lan1', 'lan4' ] });
	assert.deepEqual(config.network.kahaf_customer_dev, { '.type': 'device', name: 'br-kcustomer', type: 'bridge', bridge_empty: '1', ports: [ 'lan2', 'lan3' ] });
	assert.equal(config.network.kahaf_customer.ipaddr, '10.66.0.1');
	// Everything that was there before is as it was.
	for (const name of [ 'network', 'dhcp', 'firewall', 'wireless' ])
		for (const [ section, value ] of Object.entries(before[name]))
			if (section !== 'cfg1' || name !== 'network')
				assert.deepEqual(config[name][section], value, `${name}.${section}`);
	// Customers reach the internet and four services of the router, nothing else. The owner reaches them.
	const zone = config.firewall.kahaf_customer;
	assert.deepEqual([ zone.input, zone.forward, zone.network ], [ 'REJECT', 'REJECT', [ 'kahaf_customer' ] ]);
	const added = Object.entries(config.firewall).filter(one => !before.firewall[one[0]]).map(one => one[1]);
	assert.deepEqual(added.filter(one => one['.type'] === 'forwarding').map(one => [ one.src, one.dest ]), [ [ 'kcustomer', 'wan' ], [ 'lan', 'kcustomer' ] ]);
	assert.equal(zone.masq, '1');
	assert.deepEqual(added.filter(one => one['.type'] === 'rule').map(one => [ one.src, one.proto, one.dest_port ]),
		[ [ 'kcustomer', 'udp', '67' ], [ 'kcustomer', 'tcp udp', '53' ], [ 'kcustomer', 'tcp', '8080' ] ]);
	// A radio that is off stays off: an open network could be on it.
	assert.deepEqual(Object.keys(config.wireless).filter(one => !before.wireless[one]), [ 'kahaf_customer2' ]);
	assert.deepEqual(config.wireless.kahaf_customer2, { '.type': 'wifi-iface', device: 'radio0', mode: 'ap', network: 'kahaf_customer',
		ssid: choice.ssid, encryption: 'sae-mixed', key: choice.key, isolate: '1' });
	assert.deepEqual(config.kahaf.main, { '.type': 'service', customer: 'br-kcustomer', customer_address: '10.66.0.1' });
	assert(page.exists() && page.refusal());
	assert.deepEqual(page.ports().map(one => one.port), [ 'lan1', 'lan4' ]);
	// Later: lan4 joins the customers and lan2 returns home.
	config.kahaf.main.management = 'br-lan';
	const rest = structuredClone(config);
	assert.equal(typeof page.move(page.present(), [ 'lan3', 'lan2' ]), 'string');
	assert.equal(typeof page.move(page.present(), [ 'lan1', 'lan2', 'lan3', 'lan4' ]), 'string');
	assert.deepEqual(config, rest);
	assert.equal(page.move(page.present(), [ 'lan3', 'lan4' ]), null);
	assert.deepEqual([ config.network.cfg1.ports, config.network.kahaf_customer_dev.ports ], [ [ 'lan1', 'lan2' ], [ 'lan3', 'lan4' ] ]);
	// All sockets can leave as long as there is a Wi-Fi that is on.
	config.wireless.kahaf_customer2.disabled = '1';
	assert.equal(typeof page.move(page.present(), []), 'string');
	delete config.wireless.kahaf_customer2.disabled;
	assert.equal(page.move(page.present(), []), null);
	assert.deepEqual([ config.network.cfg1.ports, config.network.kahaf_customer_dev.ports ], [ [ 'lan1', 'lan2', 'lan3', 'lan4' ], undefined ]);
	assert.equal(page.move(page.present(), [ 'lan3' ]), null);
	for (const section of [ 'cfg1', 'kahaf_customer_dev' ])
		delete config.network[section].ports, delete rest.network[section].ports;
	assert.deepEqual(config, rest);
}
{
	const { config, page } = router(one => { one.kahaf.main.portal_port = '8090'; });
	const all = page.ports(), good = { address: '10.66.0.1', ports: [ all[0] ], ssid: '', key: '' };
	assert.equal(page.check(good, all), null);
	for (const bad of [ { address: null }, { ports: [] }, { ports: all }, { ssid: 'x'.repeat(33), key: '12345678' }, { ssid: 'ক'.repeat(11), key: '12345678' },
		{ ssid: 'a\nb', key: '12345678' }, { ssid: 'Shop', key: '1234567' }, { ssid: 'Shop', key: 'পাসওয়ার্ড১২৩' }, { ssid: 'Shop', key: 'x'.repeat(64) } ])
		assert.equal(typeof page.check({ ...good, ...bad }, all), 'string', JSON.stringify(bad));
	page.stage(good);
	assert.equal(config.firewall.kahaf_customer_page.dest_port, '8090');
	assert(!Object.keys(config.wireless).some(one => one.startsWith('kahaf')));
}
{
	// The owner's zone is the one of the panel's network. In doubt nothing is opened.
	const made = change => {
		const { config, page } = router(change);
		page.stage({ address: '10.66.0.1', ports: [ page.ports()[0] ], ssid: '', key: '' });
		return [ (config.firewall.kahaf_customer_own || {}).src, config.firewall.kahaf_customer.masq ];
	};
	const office = config => {
		config.network.office = { '.type': 'interface', device: 'br-office' };
		config.firewall.cfg3 = { '.type': 'zone', name: 'staff', network: 'office shop' };
	};
	assert.deepEqual(made(), [ 'lan', '1' ]);
	assert.deepEqual(made(c => { c.kahaf.main.management = 'br-lan'; }), [ 'lan', '1' ]);
	assert.deepEqual(made(c => { office(c); c.kahaf.main.management = 'br-office'; }), [ 'staff', '1' ]);
	for (const change of [
		c => { c.kahaf.main.management = 'br-other'; },
		c => { delete c.firewall.cfg1; },
		c => { c.kahaf.main.management = 'wan'; c.network.wan.device = 'wan'; },
		c => { c.firewall.cfg3 = { '.type': 'zone', name: 'second', network: [ 'lan' ] }; }
	])
		assert.deepEqual(made(change), [ undefined, undefined ]);
}
{
	const taken = [ ...seen, { address: '10.66.0.9', device: 'x' } ];
	assert.equal(router(one => { one.network.shop = { '.type': 'interface', ipaddr: '10.66.1.1' }; }).page.vacant(taken), '10.66.2.1');
	// These routers need a person who knows them.
	for (const change of [
		one => { one.network.v = { '.type': 'bridge-vlan', device: 'br-lan', vlan: '1' }; },
		one => { delete one.firewall.cfg2; },
		one => { one.firewall.old = { '.type': 'zone', name: 'kcustomer' }; },
		one => { one.network.old = { '.type': 'device', name: 'br-kcustomer', type: 'bridge' }; },
		one => { one.firewall.kahaf_customer_page = { '.type': 'rule' }; },
		one => { one.firewall.kahaf_customer_own = { '.type': 'forwarding' }; },
		one => { one.dhcp.kahaf_customer = { '.type': 'dhcp' }; }
	])
		assert.equal(typeof router(change).page.refusal(), 'string');
	assert.deepEqual(router(one => { delete one.wireless; }).page.radios(), []);
}
/* A browser tab. It keeps its own copy of the settings and sends only what it
 * changed, as LuCI does. */
function tab(disk) {
	const memory = {}, shown = {}, applied = [];
	let writes = [];
	const change = (config, name, section, option, value) => {
		if (option === undefined) config[name][section] = { '.type': value };
		else if (value === undefined) delete config[name][section][option];
		else config[name][section][option] = value;
	};
	const write = (...all) => { change(memory, ...all); writes.push(all); };
	const uci = {
		load: async name => {
			if (disk.broken) throw new Error('no answer');
			if (!memory[name] && disk[name]) memory[name] = structuredClone(disk[name]);
		},
		unload: names => names.forEach(name => { delete memory[name]; writes = writes.filter(one => one[0] !== name); }),
		sections: (name, type) => Object.entries(memory[name] || {}).filter(one => !type || one[1]['.type'] === type).map(one => ({ ...one[1], '.name': one[0] })),
		get: (name, section, option) => ((found) => (option ? (found || {})[option] : found) ?? null)((memory[name] || {})[section]),
		add: (name, type, section) => write(name, section, undefined, type),
		set: (name, section, option, value) => write(name, section, option, value),
		unset: (name, section, option) => write(name, section, option, undefined),
		save: async () => { writes.forEach(one => change(disk, ...one)); writes = []; }
	};
	const E = (name, attributes, children) => ({ name, attributes, children, value: '', checked: attributes.checked === '',
		replaceChildren(...all) { this.children = all; } });
	const ui = { showModal: (title, nodes) => { shown.nodes = nodes; }, hideModal: () => { delete shown.nodes; },
		createHandlerFn: (self, work) => work, changes: { apply: () => applied.push(1) } };
	const page = new Function('baseclass', 'uci', 'ui', '_', 'E', 'L', 'TextEncoder', source)(
		{ extend: one => one }, uci, ui, text => text, E, { resolveDefault: one => Promise.resolve(one).catch(() => null) }, TextEncoder);
	const all = (node, found = []) => {
		if (Array.isArray(node)) node.forEach(one => all(one, found));
		else if (node) { found.push(node); all(node.children, found); }
		return found;
	};
	const press = async (text, ports) => {
		const nodes = all(shown.nodes), go = nodes.find(one => one.name === 'button' && one.children === text);
		if (!go) return null;
		nodes.filter(one => (one.attributes || {})['data-port']).forEach(one => { one.checked = ports.includes(one.attributes['data-port']); });
		await go.attributes.click();
		return all(shown.nodes).filter(one => (one.attributes || {}).id === 'kahaf-customer-info').map(one => one.children.join('')).join('');
	};
	return { page, press, applied, start: () => Promise.all(Object.keys(disk).map(name => uci.load(name))),
		words: () => all(shown.nodes).filter(one => typeof one === 'string').join(' ') };
}

async function tabs() {
	const create = 'Create and apply', change = 'Apply', sockets = disk => [ disk.network.cfg1.ports, (disk.network.kahaf_customer_dev || {}).ports ];
	const two = async disk => {
		const both = [ tab(disk), tab(disk) ];
		for (const one of both) await one.start();
		return both;
	};
	{
		// Both pages are older than the change of the first one.
		const disk = router().config, [ a, b ] = await two(disk);
		await a.page.open(seen);
		await a.press(create, [ 'lan1' ]);
		assert.deepEqual([ sockets(disk), a.applied ], [ [ [ 'lan2', 'lan3', 'lan4' ], [ 'lan1' ] ], [ 1 ] ]);
		await b.page.open(seen);
		await b.press(create, [ 'lan2' ]);
		assert.deepEqual([ sockets(disk), b.applied ], [ [ [ 'lan2', 'lan3', 'lan4' ], [ 'lan1' ] ], [] ]);
		assert(b.words().includes('exists already'));
		// The next changes start from what is there now, also in the older page.
		await b.page.edit();
		await b.press(change, [ 'lan1', 'lan2' ]);
		await a.page.edit();
		await a.press(change, [ 'lan1', 'lan3' ]);
		assert.deepEqual(sockets(disk), [ [ 'lan4', 'lan2' ], [ 'lan1', 'lan3' ] ]);
	}
	{
		// Both windows are open before the first one saves.
		const disk = router().config, [ a, b ] = await two(disk);
		await a.page.open(seen);
		await b.page.open(seen);
		await a.press(create, [ 'lan1' ]);
		let kept = structuredClone(disk);
		for (let turn = 0; turn < 2; turn++)
			assert((await b.press(create, [ 'lan2' ])).includes('open it again'));
		assert.deepEqual([ disk, b.applied ], [ kept, [] ]);
		await a.page.edit();
		await b.page.edit();
		await a.press(change, [ 'lan1', 'lan2' ]);
		kept = structuredClone(disk);
		assert((await b.press(change, [ 'lan1', 'lan3' ])).includes('open it again'));
		// Without an answer of the router nothing is known, so nothing is saved.
		await b.page.edit();
		disk.broken = true;
		assert((await b.press(change, [ 'lan3' ])).includes('open it again'));
		await assert.rejects(b.page.edit());
		delete disk.broken;
		assert.deepEqual([ disk, b.applied ], [ kept, [] ]);
	}
	{
		// The network was removed elsewhere.
		const disk = router().config, [ a, b ] = await two(disk);
		await a.page.open(seen);
		await a.press(create, [ 'lan1' ]);
		await b.page.edit();
		delete disk.network.kahaf_customer;
		const kept = structuredClone(disk);
		await b.page.edit();
		assert.equal(await b.press(change, [ 'lan2' ]), null);
		assert(b.words().includes('not there any more'));
		assert.deepEqual(disk, kept);
	}
	console.log('PASS an older LuCI tab reads the settings again and saves nothing after a change elsewhere');
}

console.log('PASS the LuCI page only adds the customer network, moves the chosen sockets and leaves radios and other settings alone');
tabs().catch(error => { console.error(error); process.exitCode = 1; });
