'use strict';
'require baseclass';
'require poll';
'require rpc';
'require ui';
'require kahaf.script as script';

/* Sealed copies of the whole setup in the owner's Google Drive, and the way
 * back from such a file. The helper behind these calls is drive/main.c. */
const call = (name, params) => rpc.declare({ object: 'kahaf-drive', method: name, params: params || [], expect: { '': {} } });
const helper = {
	status: call('status'),
	prepare: call('prepare'),
	save: call('save', [ 'url', 'pass' ]),
	now: call('now'),
	off: call('off'),
	inspect: call('inspect', [ 'pass' ]),
	drop: call('drop'),
	restore: call('restore', [ 'made' ])
};
const place = '/var/run/kahaf-drive/upload', site = 'https://script.google.com/';

const errors = {
	clock: _('The router waits for the right time from the internet.'),
	space: _('There is not enough free memory or storage for this.'),
	copy: _('The router could not collect its settings. It tries again by itself.'),
	net: _('Google did not answer. The router tries again by itself.'),
	trust: _('The answer did not come from Google, so nothing was sent. Is the time of the router right?'),
	signin: _('Google asks for a sign-in. Open the script, Deploy, Manage deployments, and set "Who has access" to "Anyone".'),
	script: _('There is no script at this address. Copy the web app address again. It starts with https://script.google.com/macros/s/ and ends with /exec.'),
	key: _('The script has another key. Copy the script again, put it in place of the old one, then Deploy, Manage deployments, Edit, New version.'),
	answer: _('The script did not save the file. Open it at Google, Executions, and read the last line. Your Drive may be full.'),
	many: _('There were too many copies in one day. The next one goes tomorrow.'),
	large: _('The copy is larger than the router may send.'),
	file: _('This is not a backup file of Kahaf OS with the ending .kahafos.'),
	pass: _('The passphrase needs at least 12 characters, and for a file it has to be the one that was used then.'),
	damaged: _('The file is damaged. Take another one.'),
	router: _('The file belongs to another router model. Nothing was changed.'),
	newer: _('The file comes from a newer version than the one on this router. Install that version first.'),
	busy: _('The router is busy with another copy. Try again in a minute.'),
	failed: _('That did not work. Nothing was changed. The system log may say more.')
};

function when(seconds) {
	return new Date(seconds * 1000).toLocaleString('en-GB', { timeZone: 'Asia/Dhaka', dateStyle: 'medium', timeStyle: 'short' });
}

function button(text, style, disabled, action) {
	return E('button', { 'class': 'btn cbi-button ' + style, 'type': 'button', 'disabled': disabled || null,
		'click': ui.createHandlerFn(null, action) }, text);
}

function entry(id, title, type) {
	const input = E('input', { 'id': id, 'type': type, 'class': 'cbi-input-text', 'autocomplete': type === 'password' ? 'new-password' : 'off', 'spellcheck': 'false',
		'maxlength': type === 'password' ? '128' : '319', 'style': 'width:100%' });
	return [ input, E('div', { 'class': 'cbi-value' }, [ E('label', { 'class': 'cbi-value-title', 'for': id }, title), E('div', { 'class': 'cbi-value-field' }, input) ]) ];
}

/* The same text gives the same key on every device. */
const normal = input => input.value.normalize('NFC');

return baseclass.extend({
	/* Every answer without an error is a new status. */
	act: function(reply) {
		if (reply.error) {
			ui.addNotification(null, E('p', {}, errors[reply.error] || errors.failed), 'warning');
			return this.refresh();
		}
		return this.draw(reply);
	},

	refresh: function() {
		return helper.status().then(state => this.draw(state));
	},

	setup: function() {
		return helper.prepare().then(reply => reply.key ? this.form(reply.key) : this.act(reply));
	},

	form: function(key) {
		const had = this.state.on;
		const code = E('textarea', { 'id': 'kahaf-drive-script', 'readonly': '', 'rows': '6', 'wrap': 'off', 'style': 'width:100%;font-family:monospace' }, script.text(key));
		const info = E('p', { 'id': 'kahaf-drive-info', 'role': 'status' });
		const [ url, urlRow ] = entry('kahaf-drive-url', _('Web app address'), 'url');
		const [ pass, passRow ] = entry('kahaf-drive-pass', had ? _('New passphrase (empty keeps the old one)') : _('Passphrase'), 'password');
		const [ again, againRow ] = entry('kahaf-drive-again', _('Repeat passphrase'), 'password');
		const copy = () => {
			/* This page may not be encrypted, and then browsers offer no clipboard. */
			code.focus();
			code.select();
			const done = document.execCommand('copy');
			info.textContent = done ? _('Copied.') : _('Mark the whole text and copy it by hand.');
		};
		const save = () => {
			const address = url.value.trim(), secret = normal(pass);
			const wrong = !/^https:\/\/script\.google\.com\/(a\/macros\/|macros\/s\/)[\w./-]+\/exec$/.test(address) ? errors.script :
				(secret || !had) && ([...secret].length < 12 || new TextEncoder().encode(secret).length > 256) ? _('Use at least 12 characters.') :
				secret !== normal(again) ? _('The passphrases are not the same.') : '';
			if (wrong) {
				info.textContent = wrong;
				return;
			}
			return helper.save(address, secret).then(reply => {
				if (reply.error) {
					info.textContent = errors[reply.error] || errors.failed;
					return;
				}
				ui.hideModal();
				this.draw(reply);
			}).catch(() => { info.textContent = errors.failed; });
		};
		ui.showModal(_('Backup in Google Drive'), [
			E('ol', {}, [
				E('li', {}, [ button(_('Copy the script'), 'cbi-button-action', false, copy), E('br'), code ]),
				E('li', {}, [ _('Open'), ' ', E('a', { 'href': site, 'target': '_blank', 'rel': 'noreferrer noopener' }, 'script.google.com'), ' ',
					_('with your Google account, New project. Delete what stands there, paste the script, and save.') ]),
				E('li', {}, _('Deploy, New deployment, the gear, Web app. "Execute as": Me. "Who has access": Anyone. Deploy.')),
				E('li', {}, _('Authorize access and choose your account. Google warns that it has not checked the app, because you made it yourself: Advanced, Go to the project, Allow.')),
				E('li', {}, _('Copy the address under "Web app" and put it here. Choose a passphrase.'))
			]),
			urlRow, passRow, againRow,
			E('p', {}, E('strong', {}, _('Write the passphrase down and keep it away from the router. Without it nobody can open a copy, also not Kahaf OS or Google.'))),
			info,
			E('div', { 'class': 'right' }, [ button(_('Back'), '', false, () => ui.hideModal()), ' ', button(_('Save and send the first copy'), 'cbi-button-positive', false, save) ])
		]);
	},

	confirm: function(title, lines, style, action) {
		ui.showModal(title, [ ...lines.map(one => E('p', {}, one)), E('div', { 'class': 'right' }, [
			button(_('Back'), '', false, () => ui.hideModal()), ' ', button(title, style, false, action) ]) ]);
	},

	turnOff: function() {
		this.confirm(_('Turn off'), [ _('The router sends no more copies and forgets the address and the passphrase. The files in your Drive stay. To close the script too, open it at Google: Deploy, Manage deployments, Archive.') ],
			'cbi-button-negative', () => helper.off().then(reply => { ui.hideModal(); return this.act(reply); }));
	},

	/* The file goes to the router first, then the passphrase opens it there. */
	choose: function(ev) {
		return ui.uploadFile(place, ev && ev.target).then(() => this.unlock()).catch(error => {
			if (error && error.message)
				ui.addNotification(null, E('p', {}, [ error.message ]), 'warning');
		});
	},

	unlock: function() {
		const info = E('p', { 'id': 'kahaf-restore-info', 'role': 'status' });
		const [ pass, row ] = entry('kahaf-restore-pass', _('Passphrase of this file'), 'password');
		const check = () => {
			info.textContent = _('Checking the file…');
			return helper.inspect(normal(pass)).then(reply => {
				if (reply.error === 'pass' || reply.error === 'busy') {
					info.textContent = errors[reply.error];
					return;
				}
				ui.hideModal();
				if (reply.error)
					return this.act(reply);
				this.review(reply);
			}).catch(() => { info.textContent = errors.failed; });
		};
		ui.showModal(_('Restore from a backup file'), [ row, info, E('div', { 'class': 'right' }, [
			button(_('Back'), '', false, () => { ui.hideModal(); return helper.drop().then(reply => this.act(reply)); }), ' ',
			button(_('Check the file'), 'cbi-button-action', false, check) ]) ]);
	},

	review: function(file) {
		const count = n => n < 0 ? _('no customer records') : _('%d customers').format(n);
		this.confirm(_('Restore and restart'), [
			[ E('strong', {}, _('Copy of %s').format(when(file.made))), _(', with %s, made by Kahaf OS %s.').format(count(file.customers), file.version) ],
			file.here > 0 ? E('strong', {}, _('This router holds %s now. They are replaced, and everything recorded after the copy is gone.').format(count(file.here))) :
				_('This router holds %s now.').format(count(file.here)),
			_('Everything becomes as it was then: customers, payments, usage, customer pages, Wi-Fi, networks, internet connection, ZeroTier, the password of the panel and the password of the router.'),
			_('The router restarts. That takes about three minutes. Its address and its Wi-Fi names are then those of the copy. Do not take the power away.'),
			_('Never run two routers with the same copy at the same time.')
		], 'cbi-button-negative', () => helper.restore(file.made).then(reply => {
			if (reply.error) {
				ui.hideModal();
				return this.act(reply);
			}
			this.waiting = true;
			ui.showModal(_('The router restarts'), [ E('p', { 'class': 'spinning' }, _('Wait three minutes. Connect to the Wi-Fi of the copy, then open the panel as before and sign in with the password from then.')) ]);
		}));
	},

	draw: function(state) {
		this.state = state;
		if (state.broken && this.waiting) {
			this.waiting = false;
			ui.hideModal();
		}
		const late = state.on && Date.now() / 1000 - state.last > 36 * 3600;
		const text = [];
		if (!state.on)
			text.push(_('Off. With it the router sends a copy of everything to your own Google Drive, twice a day, by itself. After a reset one file brings all of it back.'));
		else {
			text.push(E('strong', {}, state.busy ? _('Sending a copy now…') : state.trouble ? _('The last copy did not arrive.') : state.last ? _('On.') : _('Waiting for the first copy.')), ' ');
			if (!state.busy && state.trouble)
				text.push(errors[state.trouble] || errors.failed, ' ');
			if (state.last)
				text.push(_('Last copy in your Drive: %s, %d KB.').format(when(state.last), Math.ceil(state.size / 1024)), ' ', late ? E('strong', {}, _('That is too long ago.') + ' ') : '');
			text.push(_('A copy goes at 03:10 and 15:10 Dhaka time, to the folder "Kahaf OS backups".'));
		}
		const row = (title, lines, buttons) => E('div', { 'class': 'cbi-value' }, [ E('label', { 'class': 'cbi-value-title' }, title),
			E('div', { 'class': 'cbi-value-field' }, [ E('div', { 'style': 'margin-bottom:.5em' }, lines), ...buttons ]) ]);
		this.place.replaceChildren(E('h3', {}, _('Backup of everything')),
			row(_('Google Drive'), text, state.on ? [
				button(_('Back up now'), 'cbi-button-action', state.busy, () => helper.now().then(reply => this.act(reply))), ' ',
				button(_('Change'), '', state.busy, () => this.setup()), ' ', button(_('Turn off'), 'cbi-button-negative', false, () => this.turnOff()) ] :
				[ button(_('Set up Google Drive'), 'cbi-button-action', false, () => this.setup()) ]),
			row(_('After a reset'), [ state.broken ? E('strong', {}, _('The last restore did not work, so the router went back to what it had.') + ' ') : '',
				_('Download the newest file from your Drive, then choose it here. Install the same or a newer Kahaf OS first.') ],
				[ button(_('Restore from a backup file'), '', state.busy, ev => this.choose(ev)) ]));
	},

	render: function() {
		this.place = E('div', { 'class': 'cbi-section', 'id': 'kahaf-drive' });
		poll.add(() => this.refresh().catch(() => null), 10);
		return this.refresh().catch(() => {
			/* Never an empty place: the owner would look for the button in vain. */
			this.place.replaceChildren(E('h3', {}, _('Backup of everything')),
				E('p', { 'class': 'alert-message warning' }, _('The router did not answer about its backups. Log out of LuCI, sign in again, and open this page once more.')));
		}).then(() => this.place);
	}
});
