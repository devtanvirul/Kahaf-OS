'use strict';
/* Stands in for Google: runs the script that the owner pastes, with a folder on
 * this disk as Drive, and answers in two steps as script.google.com does.
 * Without a folder it only checks the script itself. */
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const fs = require('node:fs');
const https = require('node:https');
const path = require('node:path');

const source = fs.readFileSync(path.join(__dirname, '../openwrt/kahaf-admin/files/luci/script.js'), 'utf8');
const script = new Function('baseclass', source)({ extend: one => one });
const signed = bytes => Array.from(bytes, one => one > 127 ? one - 256 : one);

function google(key, drive, now = () => Date.now()) {
	const properties = new Map();
	const service = {
		LockService: { getScriptLock: () => ({ waitLock: () => {}, releaseLock: () => {} }) },
		Utilities: {
			DigestAlgorithm: { SHA_256: 'sha256' },
			base64Decode: text => { if (!/^[A-Za-z0-9+/]*={0,2}$/.test(text)) throw new Error('base64'); return signed(Buffer.from(text, 'base64')); },
			computeDigest: (kind, bytes) => signed(crypto.createHash(kind).update(Buffer.from(bytes)).digest()),
			newBlob: (bytes, type, name) => ({ bytes, type, name })
		},
		PropertiesService: { getScriptProperties: () => ({ getProperty: name => properties.get(name) || null, setProperty: (name, value) => properties.set(name, value) }) },
		ContentService: { createTextOutput: text => text },
		DriveApp: drive, Date: { now }, console: { error: () => {} }
	};
	return new Function(...Object.keys(service), script.text(key) + '\nreturn { doPost, doGet };')(...Object.values(service));
}

function memory(now = () => Date.now()) {
	const folders = [];
	return {
		folders,
		getFolderById: id => { if (!folders[id - 1]) throw new Error('gone'); return folders[id - 1]; },
		createFolder: name => {
			const files = [], folder = {
				name, files, trashed: false, getId: () => String(folders.indexOf(folder) + 1), isTrashed: () => folder.trashed,
				getFiles: () => { let i = 0; return { hasNext: () => i < files.length, next: () => files[i++] }; },
				createFile: blob => {
					const at = now(), file = { trashed: false, blob, getName: () => blob.name, isTrashed: () => file.trashed, setTrashed: on => { file.trashed = on; },
						getDateCreated: () => new Date(at), getBlob: () => ({ getBytes: () => blob.bytes }) };
					files.push(file);
					return file;
				}
			};
			folders.push(folder);
			return folder;
		}
	};
}

const hash = data => crypto.createHash('sha256').update(data).digest('hex');
const KEY = 'ab'.repeat(32);

if (process.argv.length < 3) {
	let time = Date.UTC(2026, 0, 1, 3, 10);
	const drive = memory(() => time), web = google(KEY, drive, () => time), data = Buffer.from([ 0, 1, 127, 128, 200, 255 ]);
	const send = (name, more = {}) => web.doPost({ postData: { contents: [ more.key || KEY, name, more.sum || hash(data), data.toString('base64') ].join('\n') } });
	const named = () => `kahaf-os-${new Date(time).toISOString().slice(0, 10)}-${new Date(time).toISOString().slice(11, 19).replaceAll(':', '')}.kahafos`;
	assert.equal(web.doGet(), 'KAHAF READY');
	assert.equal(send(named(), { key: 'cd'.repeat(32) }), 'KAHAF KEY');
	assert.equal(web.doPost({ postData: { contents: 'x' } }), 'KAHAF KEY');
	assert.equal(web.doPost({}), 'KAHAF ERROR');
	assert.equal(send('other.txt'), 'KAHAF NAME');
	assert.equal(send(named(), { sum: hash('x') }), 'KAHAF BROKEN');
	assert.equal(drive.folders.length, 0);
	// Two a day for 500 days: the newest sixty, and one of each of twelve months.
	for (let i = 0; i < 1000; i++, time += 43200000) assert.equal(send(named()), 'KAHAF OK ' + hash(data));
	const kept = drive.folders[0].files.filter(one => !one.trashed).map(one => one.getName()).sort().reverse();
	assert.equal(drive.folders.length, 1);
	assert.deepEqual(kept.slice(0, 60), drive.folders[0].files.slice(-60).map(one => one.getName()).reverse());
	const months = kept.map(one => one.slice(9, 16));
	assert.equal(new Set(months).size, 12);
	assert.equal(kept.length, 60 + new Set(months.slice(60)).size);
	// Whoever had the key could not push the older ones out in a day.
	let many = 0;
	for (let i = 0; i < 40; i++, time += 1000) many += send(named()) === 'KAHAF MANY';
	assert(many >= 10 && many < 20, String(many));
	// A folder that the owner threw away is made again.
	drive.folders[0].trashed = true;
	assert.match(send(named()), /^KAHAF OK/);
	assert.equal(drive.folders.length, 2);
	console.log('Google script: key, name, checksum, sixty newest and twelve months, a limit for a day, a new folder.');
	return;
}

const [ , , lab, port ] = process.argv;
const mode = () => { try { return fs.readFileSync(path.join(lab, 'mode'), 'utf8').trim(); } catch { return ''; } };
const drive = memory(), answers = new Map();
let web = null;
const serve = (request, response) => {
	const now = mode(), parts = [];
	request.on('data', one => parts.push(one));
	request.on('end', () => {
		const host = request.headers.host, head = { 'Content-Type': 'text/plain' };
		fs.appendFileSync(path.join(lab, 'requests'), JSON.stringify([ request.method, host, request.url, request.headers ]) + '\n');
		if (host === 'answers.test') {
			if (request.method !== 'GET') return response.writeHead(405).end();
			if (now === 'silent') return request.socket.destroy();
			return response.writeHead(200, head).end(answers.get(request.url)); // In chunks, as node does it.
		}
		const away = where => response.writeHead(302, { Location: where }).end('<HTML>Moved</HTML>');
		if (now === 'signin') return away('https://accounts.google.com/ServiceLogin?continue=x');
		if (now === 'elsewhere') return away('https://evil.test/echo');
		if (now === 'gone') return response.writeHead(404, head).end('<html>not found</html>');
		if (now === 'error') return response.writeHead(500, head).end('');
		const key = fs.readFileSync(path.join(lab, 'key'), 'utf8');
		web = web || google(key, drive);
		const before = drive.folders[0] ? drive.folders[0].files.length : 0;
		const run = now === 'otherkey' ? google('0'.repeat(64), memory()) : web;
		let text = run.doPost({ postData: { contents: Buffer.concat(parts).toString() } });
		if (now === 'lie') text = 'KAHAF OK ' + '0'.repeat(64);
		if (now === 'page') text = '<html>Exception</html>';
		for (const file of drive.folders[0] ? drive.folders[0].files.slice(before) : [])
			fs.writeFileSync(path.join(lab, 'drive', file.getName()), Buffer.from(file.blob.bytes));
		const where = '/macros/echo?user_content_key=' + crypto.randomBytes(20).toString('hex') + '&lib=x';
		answers.set(where, text);
		setTimeout(() => away('https://answers.test' + where), now === 'slow' ? 3000 : 0);
	});
};
const pair = name => ({ key: fs.readFileSync(path.join(lab, name + '.key')), cert: fs.readFileSync(path.join(lab, name + '.crt')) });
https.createServer(pair('google'), serve).listen(Number(port), '127.0.0.1');
https.createServer(pair('strange'), serve).listen(Number(port) + 1, '127.0.0.1');
