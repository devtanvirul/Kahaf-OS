'use strict';
/* What the fourth line of the LuCI setup page says. Stand-ins play LuCI. */
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

const source = fs.readFileSync(path.join(__dirname, '../openwrt/kahaf-admin/files/luci/setup.js'), 'utf8');
String.prototype.format = function(...all) { return this.replace(/%[sd]/g, () => String(all.shift())); };

const main = { address: '10.23.1.1', management: 'own', customer: 'client', enabled: '1', https: '1' };
const done = {
	clock: true, owner: true, serving: false, window: 'done', left: 0,
	certificate: { address: '10.23.1.1', valid: true, until: 1800000000, fingerprint: 'AA' }
};

function panel(options, state, reading, back = 4) {
	const saved = { ...main, ...options }, rows = [];
	const page = new Function('form', 'poll', 'rpc', 'uci', 'ui', 'view', 'customers', 'outside', '_', 'E', 'L', 'window', source)(
		{}, {}, { declare: () => () => null }, { get: (config, section, option) => reading ? null : option ? saved[option] : saved }, { createHandlerFn: () => null },
		{ extend: one => one }, { exists: () => true }, {}, text => text,
		(name, attributes, children) => ({ name, attributes, children }), { url: where => '/luci/' + where },
		{ location: { protocol: 'http:' } });
	page.place = { replaceChildren: (...all) => rows.push(...all) };
	page.draw({ ...done, ...state });
	if (reading)
		return rows;
	const text = [], links = [];
	const walk = one => {
		if (Array.isArray(one)) return one.forEach(walk);
		if (typeof one === 'string') return void text.push(one);
		if (!one) return;
		if (one.name === 'a') links.push(one.attributes.href);
		walk(one.children);
	};
	walk(rows.at(-back));
	return { text: text.join(''), links };
}

const log = '/luci/admin/status/logs';
assert.deepEqual(panel({}, { serving: true }), { text: '4. PanelRunning at https://10.23.1.1:8443/', links: [ 'https://10.23.1.1:8443/' ] });
// Everything is done and it still does not run: the reason is in the log.
const stuck = panel({}, {});
assert(stuck.text.includes('although the steps above are done') && stuck.text.includes('Not started'));
assert.deepEqual(stuck.links, [ log ]);
// Something is still to do. Then the log would only mislead.
for (const [ options, state ] of [ [ { enabled: '0' }, {} ], [ { https: undefined }, {} ], [ { address: undefined }, {} ], [ { customer: undefined }, {} ],
	[ {}, { owner: false } ], [ {}, { certificate: undefined } ], [ {}, { certificate: { ...done.certificate, address: '10.23.9.9' } } ],
	[ {}, { window: 'open' } ] ]) {
	const early = panel(options, state);
	assert(early.text.includes('It starts when the steps above are done') && !early.links.length, JSON.stringify([ options, state ]));
}
// The end of the certificate, and a word about the renewal only when there is one to say.
const at = day => Date.UTC(2027, 0, day) / 1000, lasting = { ...done.certificate, until: Date.UTC(2029, 5, 15) / 1000 };
const certificate = renewal => panel({}, { certificate: lasting, renewal }, false, 6).text;
for (const renewal of [ undefined, { last: 0, failed: 0 } ])
	assert.match(certificate(renewal), /^2\. CertificateValid until [^.]*2029\. The router renews it by itself 45 days before\. SHA-256/);
assert.match(certificate({ last: at(5), failed: 0 }), /Last automatic renewal: [^.]*2027\. SHA-256/);
assert.match(certificate({ last: 0, failed: at(5) }), /The automatic renewal failed on [^.]*2027\. The old certificate stays in use/);
// The file for the owner's own devices: what it covers, and when it is too old.
const covers = (...all) => ({ fingerprint: 'BB', until: 1, home: true, remote: true, covers: all });
const warnings = (state, options) => panel(options || {}, { serving: true, ...state }, false, 1);
const far = { remote: '1' }, tunnel = { remote_certificate: { ...done.certificate, address: '10.9.9.9' } };
assert.match(warnings({}).text, /^7\. Browser warningsOff\..*finish line 5 first.*Stop the warnings$/);
assert.match(warnings({ serving: false }).text, /Finish line 4 first/);
assert(!/line [45] first/.test(warnings(tunnel, far).text));
let file = warnings({ authority: covers('10.23.1.1') });
assert.match(file.text, /On\. The file vouches for 10\.23\.1\.1\. Open this/);
assert.deepEqual(file.links, [ 'https://10.23.1.1:8443/kahaf-ca.crt' ]);
assert.match(warnings({ authority: covers('10.23.1.1'), ...tunnel }, far).text, /Not for 10\.9\.9\.9\. Make a new file/);
assert.match(warnings({ authority: { ...covers('10.23.1.1', '10.9.9.9'), remote: false }, ...tunnel }, far).text, /older than the file/);
assert(!/Not for|older/.test(warnings({ authority: { ...covers('10.23.1.1'), remote: false } }).text));
assert(!/Not for|older/.test(warnings({ authority: covers('10.23.1.1', '10.9.9.9'), ...tunnel }, far).text));
// While a customer dialog reads the settings again, the page stays as it is.
assert.deepEqual(panel({}, { serving: true }, true), []);
console.log('LuCI setup page: running, stuck with the way to the log, and not finished yet passed.');
