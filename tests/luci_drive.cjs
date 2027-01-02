'use strict';
/* The part of the LuCI page for copies in Google Drive. Stand-ins play LuCI. */
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const read = name => fs.readFileSync(path.join(__dirname, '../openwrt/kahaf-admin/files/luci', name), 'utf8');
String.prototype.format = function(...all) { return this.replace(/%[sd]/g, () => String(all.shift())); };

const script = new Function('baseclass', read('script.js'))({ extend: one => one });
const key = 'ab'.repeat(32), pasted = script.text(key);
assert(pasted.includes(`const KEY = '${key}';`) && !pasted.includes('@KEY@') && !pasted.includes('`'));
new Function(pasted);

const calls = [], answers = {};
function page(state) {
	const all = [], modal = [];
	const make = (name, attributes, children) => ({ name, attributes: attributes || {}, children, value: '', textContent: '', replaceChildren: (...rows) => make.replaced(rows) });
	const text = one => Array.isArray(one) ? one.map(text).join('') : typeof one === 'string' ? one : one ? (one.textContent || '') + text(one.children) : '';
	const find = (one, name) => Array.isArray(one) ? one.flatMap(part => find(part, name)) : one && typeof one === 'object' ? [ ...(one.attributes.id === name || one.name === 'button' && text(one) === name ? [ one ] : []), ...find(one.children, name) ] : [];
	const drive = new Function('baseclass', 'poll', 'rpc', 'ui', 'script', '_', 'E', read('drive.js'))({ extend: one => one }, { add: () => {} },
		{ declare: what => (...values) => { calls.push([ what.method, ...values ]); return Promise.resolve(answers[what.method]); } },
		{ createHandlerFn: (self, action) => action, showModal: (title, body) => { modal.splice(0, Infinity, title, ...body); }, hideModal: () => modal.splice(0), addNotification: (title, body) => all.push(text(body)),
			uploadFile: where => { calls.push([ 'upload', where ]); return Promise.resolve({}); } }, script, one => one, make);
	drive.place = { replaceChildren: (...rows) => { drive.rows = rows; } };
	drive.draw(state);
	return { drive, make, text, modal, notes: all, says: () => text(drive.rows), asks: () => text(modal), press: name => find([ drive.rows, modal ], name).at(-1).attributes.click(), field: name => find(modal, name)[0], button: name => find([ drive.rows, modal ], name)[0] };
}
const off = { on: false, busy: false, tried: 0, last: 0, size: 0, trouble: '', broken: false };
const now = Math.floor(Date.now() / 1000), on = { ...off, on: true, tried: now, last: now - 60, size: 2048 };

(async () => {
	assert.match(page(off).says(), /Off\. With it.*twice a day.*Set up Google Drive/);
	assert.match(page(on).says(), /On\. Last copy in your Drive: .*2 KB\. A copy goes at 03:10 and 15:10/);
	assert.match(page({ ...on, trouble: 'signin' }).says(), /did not arrive\..*"Anyone"/);
	assert.match(page({ ...on, last: now - 40 * 3600 }).says(), /too long ago/);
	assert.match(page({ ...on, busy: true }).says(), /Sending a copy now/);
	assert(page({ ...on, busy: true }).button('Back up now').attributes.disabled);
	// Setting it up.
	Object.assign(answers, { prepare: { key }, save: on, drop: off, status: off });
	let p = page(off);
	await p.press('Set up Google Drive');
	assert(p.field('kahaf-drive-script').children === pasted && /Write the passphrase down/.test(p.asks()));
	const good = 'https://script.google.com/macros/s/AKfycb_x-y/exec', fill = (url, a, b) => { p.field('kahaf-drive-url').value = url; p.field('kahaf-drive-pass').value = a; p.field('kahaf-drive-again').value = b; };
	for (const [ url, a, b, why ] of [ [ 'https://evil.example/exec', 'x'.repeat(12), 'x'.repeat(12), /no script/ ], [ good, 'short', 'short', /12 characters/ ], [ good, 'x'.repeat(12), 'y'.repeat(12), /not the same/ ], [ good, '', '', /12 characters/ ] ]) {
		fill(url, a, b);
		await p.press('Save and send the first copy');
		assert.match(p.field('kahaf-drive-info').textContent, why);
	}
	assert(!calls.some(one => one[0] === 'save'));
	fill(' ' + good + ' ', 'e\u0301'.repeat(12), '\u00e9'.repeat(12));
	await p.press('Save and send the first copy');
	assert.deepEqual(calls.at(-1), [ 'save', good, '\u00e9'.repeat(12) ]);
	assert(!p.modal.length && /On\./.test(p.says()));
	// Going back: wrong passphrase, then what would be replaced, then only after a press.
	p = page(off);
	answers.inspect = { error: 'pass' };
	await p.press('Restore from a backup file');
	assert.deepEqual(calls.at(-1), [ 'upload', '/var/run/kahaf-drive/upload' ]);
	p.field('kahaf-restore-pass').value = 'wrong';
	await p.press('Check the file');
	assert.match(p.field('kahaf-restore-info').textContent, /used then/);
	answers.inspect = { made: now, customers: 48, version: '0.71.0', release: '25.12.6', here: 5 };
	await p.press('Check the file');
	assert.match(p.asks(), /with 48 customers, made by Kahaf OS 0\.71\.0.*holds 5 customers now\. They are replaced/);
	assert(!calls.some(one => one[0] === 'restore'));
	answers.restore = { restoring: true };
	await p.press('Restore and restart');
	assert.deepEqual(calls.at(-1), [ 'restore', now ]);
	assert.match(p.asks(), /Wait three minutes/);
	p.drive.draw({ ...off, broken: true });
	assert(!p.modal.length && /went back to what it had/.test(p.says()));
	answers.inspect = { error: 'router' };
	await p.press('Restore from a backup file');
	await p.press('Check the file');
	assert.match(p.notes.at(-1), /another router model/);
	// A router that does not answer is named, and the place is never empty.
	const old = p.drive.refresh;
	p.drive.refresh = () => Promise.reject(new Error('Access denied'));
	const shown = new Promise(done => { p.drive.shown = done; });
	p.make.replaced = rows => p.drive.shown(rows);
	await p.drive.render();
	assert.match(p.text(await shown), /Backup of everything.*did not answer.*sign in again/);
	p.drive.refresh = old;
	console.log('LuCI copies in Google Drive: set up, trouble in words, and a restore only after the file was shown.');
})().catch(error => { console.error(error); process.exit(1); });
