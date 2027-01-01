'use strict';
'require form';
'require poll';
'require rpc';
'require uci';
'require ui';
'require view';
'require kahaf.customer as customers';
'require kahaf.remote as outside';
'require kahaf.drive as drive';

/* First setup of Kahaf OS and the owner password. The daily work happens in
 * the panel itself. The helper behind these calls is setup/main.c. */
const call = name => rpc.declare({ object: 'kahaf', method: name, expect: { '': {} } });
const helper = {
	status: call('status'),
	certificate: call('certificate'),
	renew: call('renew'),
	password: call('password'),
	recover: call('recover'),
	cancel: call('cancel'),
	join: call('join'),
	leave: call('leave'),
	remote: call('remote'),
	luci_on: call('luci_on'),
	luci_off: call('luci_off'),
	trust: call('trust'),
	distrust: call('distrust')
};

const errors = {
	clock: _('The router clock is not set yet. Wait until it has the time from the internet, then try again.'),
	network: _('Choose and apply the two networks first. Both must be up.'),
	certificate: _('Create the certificate for the panel address first.'),
	exists: _('This is already done.'),
	missing: _('There is nothing to renew or reset yet.'),
	open: _('A password window is open. Finish or cancel it first.'),
	package: _('The package zerotier is not installed. Install it under System → Software, then try again.'),
	other: _('ZeroTier on this router already has another network. Nothing was changed. Remove that network first.'),
	unsaved: _('There are unsaved changes in LuCI. Save or revert them first.'),
	approval: _('This router has no address from ZeroTier yet. Approve it there first.'),
	closed: _('The password window is already closed.'),
	root: _('This router has no password yet. Set one under System → Administration first.'),
	remote: _('Finish line 5 first. The panel from outside has to run.'),
	zone: _('The firewall zone kremote was changed or is missing. Turn line 5 off and set it up again.'),
	luci: _('LuCI did not start for the outside, so it was closed again. The system log may say more. It needs the package luci-ssl.'),
	failed: _('That did not work. Nothing was changed. The system log may say more.')
};

function warn(text) {
	ui.addNotification(null, E('p', {}, text), 'warning');
}

function button(text, style, disabled, action) {
	return E('button', {
		'class': 'btn cbi-button ' + style,
		'type': 'button',
		'disabled': disabled || null,
		'click': ui.createHandlerFn(null, action)
	}, text);
}

return view.extend({
	load: function() {
		return Promise.all([ helper.status(), uci.load('kahaf'), uci.load('network'), uci.load('firewall'), uci.load('dhcp'),
			L.resolveDefault(uci.load('wireless')) ]);
	},

	panel: function(address) {
		return 'https://%s:8443/'.format(address);
	},

	/* Values go into arrays, so LuCI adds them as text and never as markup.
	 * Every answer of the helper without an error is a new status. */
	act: function(name) {
		return helper[name]().then(reply => {
			if (reply.error) {
				warn(errors[reply.error] || errors.failed);
				return this.refresh();
			}
			if (reply.code)
				return this.showCode(reply);
			/* These change options themselves. The page has to see that. */
			if (![ 'leave', 'remote', 'luci_on', 'luci_off' ].includes(name))
				return this.draw(reply);
			uci.unload('kahaf');
			return uci.load('kahaf').then(() => this.draw(reply));
		}).catch(() => warn(this.away() && [ 'leave', 'luci_off' ].includes(name) ?
			_('Turned off. This page was open from outside and does not answer any more.') : errors.failed));
	},

	/* This page came through the tunnel. */
	away: function() {
		return window.location.port === '8444';
	},

	refresh: function() {
		return helper.status().then(state => this.draw(state));
	},

	confirm: function(title, text, name) {
		ui.showModal(title, [
			E('p', {}, text),
			E('div', { 'class': 'right' }, [
				button(_('Back'), '', false, () => ui.hideModal()), ' ',
				button(title, 'cbi-button-negative', false, () => this.act(name).then(() => {
					if (!this.showing)
						ui.hideModal();
				}))
			])
		]);
	},

	showCode: function(reply) {
		const left = E('strong', {}, String(reply.left));
		const print = this.state.certificate ? this.state.certificate.fingerprint : '';
		this.showing = true;
		ui.showModal(_('Choose the owner password'), [
			E('ol', {}, [
				E('li', {}, [ _('Open'), ' ', E('a', {
					'href': this.panel(reply.address), 'target': '_blank', 'rel': 'noreferrer noopener'
				}, this.panel(reply.address)), '. ',
					_('The browser does not know this router yet and shows a warning. Look at the certificate there and continue only when its SHA-256 fingerprint is the same as this one:'), E('br'),
					E('code', { 'style': 'word-break:break-all' }, print) ]),
				E('li', {}, [ _('Enter this code there. It works once:'), E('br'),
					E('code', { 'id': 'kahaf-code', 'style': 'font-size:120%;word-break:break-all' }, reply.code) ]),
				E('li', {}, _('Choose the password there, not here.'))
			]),
			E('p', {}, [ _('Seconds left:'), ' ', left ]),
			E('div', { 'class': 'right' }, button(_('Cancel'), '', false, () =>
				helper.cancel().then(() => this.watch(left))))
		]);
		this.watcher = () => this.watch(left);
		poll.add(this.watcher, 3);
	},

	/* When a certificate ends and what the router did about it by itself. */
	validity: function(cert) {
		const renewal = this.state.renewal || {};
		const day = seconds => new Date(seconds * 1000).toLocaleDateString(undefined, { dateStyle: 'medium' });
		return [ cert.valid ? '' : E('strong', {}, _('Expired.') + ' '),
			_('Valid until %s. The router renews it by itself 45 days before.').format(day(cert.until)), ' ',
			renewal.last ? _('Last automatic renewal: %s.').format(day(renewal.last)) + ' ' : '',
			renewal.failed ? E('strong', { 'class': 'kahaf-renewal-failed' },
				_('The automatic renewal failed on %s. The old certificate stays in use and the router tries again every hour. You can also renew it here.').format(day(renewal.failed)) + ' ') : '' ];
	},

	/* Runs while the code is on the screen. */
	watch: function(left) {
		return helper.status().then(state => {
			if (!this.showing)
				return;
			if (state.window === 'open') {
				left.textContent = String(state.left);
				return;
			}
			this.showing = false;
			poll.remove(this.watcher);
			this.draw(state);
			ui.showModal(state.window === 'done' ? _('The password is saved') : _('No password was saved'), [
				E('p', {}, state.window === 'done' ?
					_('Sign in to the panel with it. If the panel is still off, switch it on below and apply.') :
					_('The time ran out, the code was wrong too often, or the window was cancelled. You can start again.')),
				E('div', { 'class': 'right' }, button(_('Close'), 'cbi-button-action', false, () => ui.hideModal()))
			]);
		});
	},

	/* The text and the buttons of the last line, one step at a time. */
	outside: function(state, busy) {
		const tunnel = state.tunnel || {}, cert = state.remote_certificate;
		const on = uci.get('kahaf', 'main', 'remote') === '1' && uci.get('kahaf', 'main', 'remote_network');
		const setup = text => button(text, '', busy, () => outside.open().catch(() => warn(errors.failed)));
		const off = button(_('Turn off'), 'cbi-button-negative', busy, () => this.act('leave'));
		if (!on)
			return [ _('Off. With it you reach the panel from anywhere through your own ZeroTier network.'), setup(_('Set up')) ];
		if (!tunnel.installed)
			return [ errors.package, off ];
		if (!tunnel.joined)
			return [ _('The network is saved. The router has not joined it yet.'),
				[ button(_('Connect'), 'cbi-button-action', busy, () => this.act('join')), ' ', setup(_('Change')), ' ', off ] ];
		if (!tunnel.address)
			return [ [ _('Waiting for your approval. At ZeroTier, approve the member with this number:'), ' ',
				E('code', { 'id': 'kahaf-remote-node' }, tunnel.node || '-') ], off ];
		if (!cert || !cert.valid || cert.address !== tunnel.address || uci.get('kahaf', 'main', 'remote_address') !== tunnel.address)
			return [ _('Connected as %s. The panel needs a certificate for this address.').format(tunnel.address),
				[ button(_('Create certificate'), 'cbi-button-action', busy, () => this.act('remote')), ' ', off ] ];
		return [ [ state.remote ? _('Running at') : _('Not running yet. After a change it can take half a minute. The address is'), ' ', E('a', {
			'id': 'kahaf-remote', 'href': this.panel(tunnel.address), 'target': '_blank', 'rel': 'noreferrer noopener'
		}, this.panel(tunnel.address)), E('br'), ...this.validity(cert), _('SHA-256 fingerprint:'), E('br'),
			E('code', { 'style': 'word-break:break-all' }, cert.fingerprint) ],
			[ button(_('Renew certificate'), '', busy, () => this.confirm(_('Renew certificate'),
				_('The fingerprint changes. Every browser asks about the panel again.'), 'remote')), ' ', off ] ];
	},

	/* LuCI itself through the same network. Closed unless the owner opens it. */
	luci: function(state, busy) {
		const luci = state.luci || {}, address = uci.get('kahaf', 'main', 'remote_address');
		const url = 'https://%s:8444/'.format(address);
		if (!luci.on)
			return [ [ _('Off. With it this OpenWrt page opens through the same ZeroTier network too, over HTTPS only.'), ' ',
				!state.remote ? errors.remote : !luci.password ? errors.root : '' ],
				button(_('Open LuCI from outside'), '', busy || !state.remote || !luci.password, () => this.confirm(_('Open LuCI from outside'), [
					_('Whoever has a device that you approved at ZeroTier and the router password can then change everything on this router. Use a long router password.'), E('br'), E('br'),
					_('A wrong network change from outside can cut you off until you are at the router again. Always use "Save & Apply" there: LuCI takes the change back by itself when your browser cannot reach the router any more. Never use "Apply unchecked".'), E('br'), E('br'),
					_('SSH stays closed. Customers and the internet side cannot reach it.')
				], 'luci_on')) ];
		return [ [ E('strong', {}, _('On.')), ' ', luci.serving ? _('Running at') : _('Not running yet. After a change it can take half a minute. The address is'), ' ', E('a', {
			'id': 'kahaf-luci', 'href': url, 'target': '_blank', 'rel': 'noreferrer noopener'
		}, url), '. ', _('It has the same certificate as line 5.') ],
			button(_('Turn off'), 'cbi-button-negative', false, () => this.act('luci_off')) ];
	},

	/* One file for the owner's own devices, and no browser warns any more. */
	trust: function(state, busy) {
		const ca = state.authority, home = uci.get('kahaf', 'main', 'address');
		const far = uci.get('kahaf', 'main', 'remote') === '1' && state.remote_certificate ? state.remote_certificate.address : '';
		const wanted = [ home, far ].filter(one => one);
		if (!ca)
			return [ [ _('Off. Browsers warn about this router because it vouches for itself. With this on you install one file on each of your own devices, once, and they stop.'), ' ',
				!state.serving ? _('Finish line 4 first. The panel has to run.') :
				!far ? _('If you want the panel from outside too, finish line 5 first: a new address needs a new file.') : '' ],
				button(_('Stop the warnings'), '', busy || !state.serving, () => this.confirm(_('Stop the warnings'), [
					_('The router makes a file that can vouch for %s and for nothing else. Install it on your own devices only, never on a customer\'s.').format(wanted.join(_(' and '))), E('br'), E('br'),
					_('Until a device has the file, its browser asks once more, because the certificates are new. Android then shows that the network may be monitored. That means this file and is no fault.'), E('br'), E('br'),
					_('A backup made by LuCI holds the key of it. Keep such a backup to yourself.')
				], 'trust')) ];
		const missing = wanted.filter(one => !ca.covers.includes(one));
		const old = !missing.length && (!ca.home || far && !ca.remote);
		const link = 'https://%s:8443/kahaf-ca.crt'.format(this.away() && far ? far : home);
		const item = (name, text) => E('li', {}, [ E('strong', {}, name + ':'), ' ', text ]);
		return [ [ E('strong', {}, _('On.')), ' ', _('The file vouches for %s.').format(ca.covers.join(_(' and '))), ' ',
			missing.length ? E('strong', {}, _('Not for %s. Make a new file and install it again.').format(missing.join(_(' and '))) + ' ') : '',
			old ? E('strong', {}, _('A certificate is older than the file. Press "Renew certificate" above.') + ' ') : '',
			_('Open this on each of your own devices and install it:'), ' ', E('a', {
				'id': 'kahaf-authority', 'href': link, 'target': '_blank', 'rel': 'noreferrer noopener'
			}, link), E('ul', {}, [
				item('Android', _('after the download Settings, search for "CA certificate", Install anyway, choose the file.')),
				item('iPhone', _('open it in Safari, Allow, then Settings, Profile Downloaded, Install. Then General, About, Certificate Trust Settings: switch it on.')),
				item('Windows', _('open the file, Install Certificate, Current User, "Place all certificates in the following store", Trusted Root Certification Authorities. Restart the browser.'))
			]), _('SHA-256 fingerprint:'), E('br'), E('code', { 'style': 'word-break:break-all' }, ca.fingerprint) ],
			[ button(_('New file'), missing.length ? 'cbi-button-action' : '', busy, () => this.confirm(_('New file'),
				_('The old file stops working. Every device needs the new one, and the old one can be deleted there.'), 'trust')), ' ',
			button(_('Turn off'), 'cbi-button-negative', busy, () => this.confirm(_('Turn off'),
				_('The browsers warn again. Delete the file "Kahaf router" on your devices too.'), 'distrust')) ] ];
	},

	draw: function(state) {
		this.state = state;
		/* The customer dialogs read the settings again. The next answer draws. */
		if (!uci.get('kahaf', 'main'))
			return;
		const saved = uci.get('kahaf', 'main', 'address');
		const chosen = saved && uci.get('kahaf', 'main', 'management') && uci.get('kahaf', 'main', 'customer');
		const cert = state.certificate;
		const fits = cert && cert.valid && cert.address === saved;
		const busy = state.window === 'open';
		const ready = chosen && fits && state.owner && !busy &&
			uci.get('kahaf', 'main', 'enabled') === '1' && uci.get('kahaf', 'main', 'https') === '1';
		const row = (title, text, control) => E('div', { 'class': 'cbi-value' }, [
			E('label', { 'class': 'cbi-value-title' }, title),
			E('div', { 'class': 'cbi-value-field' }, [ E('div', { 'style': 'margin-bottom:.5em' }, [].concat(text)) ].concat(control || ''))
		]);
		const rows = [
			row(_('1. Networks'), chosen ?
				_('Panel at %s. Customers on %s.').format(saved, uci.get('kahaf', 'main', 'customer')) :
				_('Choose the two networks below, then Save & Apply.'),
				customers.exists() ? button(_('Change customer sockets'), '', busy, () => customers.edit().catch(() => warn(errors.failed))) : button(_('Create customer network'), '', busy, () => customers.open(state.addresses || []).catch(() => warn(errors.failed)))),
			row(_('2. Certificate'), !cert ? _('The panel only works over HTTPS. Create its certificate for the address above.') : [
				cert.address === saved || !saved ? '' : E('strong', {}, _('It belongs to %s. Renew it.').format(cert.address) + ' '),
				...this.validity(cert), _('SHA-256 fingerprint:'), E('br'),
				E('code', { 'id': 'kahaf-fingerprint', 'style': 'word-break:break-all' }, cert.fingerprint)
			], !cert ? button(_('Create certificate'), 'cbi-button-action', !chosen || busy, () => this.act('certificate')) :
				button(_('Renew certificate'), fits ? '' : 'cbi-button-action', !chosen || busy, () => this.confirm(_('Renew certificate'),
					_('The fingerprint changes. Every browser asks about the panel again, and open panel pages may need a new sign-in.'), 'renew'))),
			row(_('3. Owner password'), busy && !this.showing ? _('A password window is open.') :
				state.owner ? _('Set. Customers and payments are kept when you reset it.') : _('Not set.'),
			busy && !this.showing ? button(_('Cancel'), '', false, () => this.act('cancel')) : state.owner ?
				button(_('Reset password'), '', !fits || busy, () => this.confirm(_('Reset password'),
					_('The panel stops for up to five minutes, until you have chosen a new password or cancelled. The internet keeps working.'), 'recover')) :
				button(_('Set owner password'), 'cbi-button-action', !fits || busy, () => this.act('password'))),
			row(_('4. Panel'), state.serving ? [ _('Running at'), ' ', E('a', {
				'id': 'kahaf-panel', 'href': this.panel(saved), 'target': '_blank', 'rel': 'noreferrer noopener'
			}, this.panel(saved)) ] : ready ? [
				_('Not running, although the steps above are done. After a change it can take half a minute. If it stays like this, the reason is in the'), ' ',
				E('a', { 'href': L.url('admin/status/logs') }, _('system log')), _(', in the lines with kahaf and "Not started".')
			] : _('Not running. It starts when the steps above are done and the panel is switched on below.'))
		];
		rows.push(row(_('5. Panel from outside'), ...this.outside(state, busy)));
		rows.push(row(_('6. OpenWrt (LuCI) from outside'), ...this.luci(state, busy)));
		rows.push(row(_('7. Browser warnings'), ...this.trust(state, busy)));
		if (!state.clock)
			rows.unshift(E('div', { 'class': 'alert-message warning' }, errors.clock));
		if (window.location.protocol !== 'https:')
			rows.unshift(E('div', { 'class': 'alert-message notice' },
				_('This LuCI page itself is not encrypted. Do the setup from a device and a network that only you use.')));
		this.place.replaceChildren(...rows);
	},

	render: function(data) {
		const state = data[0];
		const addresses = state.addresses || [];
		const outside = customers.outside();
		const networks = (s, name, device, title, text) => {
			const o = s.option(form.ListValue, name, title, text);
			const saved = uci.get('kahaf', 'main', name);
			o.value('', _('-- choose --'));
			addresses.filter(one => !outside.includes(one.device) || one.address === saved)
				.forEach(one => o.value(one.address, '%s (%s)'.format(one.address, one.device)));
			if (/^[0-9.]+$/.test(saved || '') && !addresses.some(one => one.address === saved))
				o.value(saved, _('%s (not on this router now)').format(saved));
			o.write = (id, value) => {
				const found = addresses.find(one => one.address === value);
				uci.set('kahaf', id, name, value);
				if (found)
					uci.set('kahaf', id, device, found.device);
			};
			o.remove = id => {
				uci.unset('kahaf', id, name);
				uci.unset('kahaf', id, device);
			};
			return o;
		};
		const flag = (s, name, title, text, needs) => {
			const o = s.option(form.Flag, name, title, text);
			o.rmempty = false;
			if (needs) {
				o.depends(needs, '1');
				o.retain = true;
			}
			return o;
		};

		const map = new form.Map('kahaf');
		let s = map.section(form.NamedSection, 'main', 'service', _('Networks'),
			_('These settings only choose networks that exist. Nothing about the networks themselves changes here.'));
		s.anonymous = true;
		s.addremove = false;
		networks(s, 'address', 'management', _('Your own network'), _('The admin panel answers only here.'));
		const second = networks(s, 'customer_address', 'customer', _('Customer network'),
			_('The network of your paying customers. It must be another one than your own.'));
		second.validate = function(id, value) {
			const device = address => (addresses.find(one => one.address === address) || {}).device || address;
			const own = this.section.formvalue(id, 'address');
			return !value || !own || device(value) !== device(own) || _('Choose two different networks.');
		};
		let o = s.option(form.ListValue, 'wan', _('Internet device'), _('For the speed and the state of the internet line in the panel. Automatic is right for one internet line.'));
		o.value('', _('Automatic'));
		(state.devices || []).forEach(one => o.value(one));
		o.optional = true;

		s = map.section(form.NamedSection, 'main', 'service', _('What runs'), _('Everything is off until you switch it on.'));
		s.anonymous = true;
		s.addremove = false;
		o = flag(s, 'enabled', _('Admin panel'), _('Starts after a restart too.'));
		o.write = (id, value) => {
			uci.set('kahaf', id, 'enabled', value);
			uci.set('kahaf', id, 'https', value);
		};
		flag(s, 'billing', _('Billing'), _('Customers, payments and reports. Without it the panel can only be read.'), 'enabled');
		flag(s, 'portal', _('Customer page'), _('Shows each customer their own status and your notice, in Bengali.'), 'billing');
		flag(s, 'traffic', _('Usage'), _('Counts how much each registered device uses.'), 'billing');
		flag(s, 'policy', _('Access by plan'),
			_('Expired, blocked and unregistered devices on the customer network lose internet as soon as this is on. Register the devices first.'), 'billing');
		flag(s, 'control', _('System page'), _('Lets the panel switch these parts and plan restarts.'), 'billing');
		flag(s, 'network', _('Network page'), _('Lets the panel change customer Wi-Fi and DHCP. Unconfirmed changes go back by themselves.'), 'control');
		o = s.option(form.ListValue, 'uplink', _('Internet connection'),
			_('Lets the Network page change how this interface connects. Leave it off if you are not sure.'));
		o.value('', _('Off'));
		(state.networks || []).forEach(one => o.value(one));
		o.depends('network', '1');
		o.optional = true;
		o.retain = true;

		this.place = E('div', { 'class': 'cbi-section', 'id': 'kahaf-steps' });
		this.draw(state);
		poll.add(() => this.showing ? null : this.refresh(), 10);
		return Promise.all([ map.render(), drive.render() ]).then(([ node, copies ]) => E('div', {}, [
			E('h2', {}, _('Kahaf OS')),
			E('div', { 'class': 'cbi-map-descr' }, _('Set up the panel here once. After that you only need this page for the way from outside and to reset the password.')),
			this.place, copies, node,
			E('p', { 'id': 'kahaf-author', 'style': 'text-align:center;opacity:.7' }, [ 'Developed by Tanvirul Islam · ',
				E('a', { 'href': 'https://devtanvirul.com/', 'target': '_blank', 'rel': 'noreferrer noopener' }, 'devtanvirul.com') ])
		]));
	}
});
