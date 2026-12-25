'use strict';
'require baseclass';
'require uci';
'require ui';

/* Creates a separate network for paying customers: a bridge with the chosen
 * sockets and an optional Wi-Fi, an address pool and a firewall zone that only
 * reaches the internet. The owner's own network can open the pages of customer
 * routers there. LuCI applies it, and takes it back after 90 seconds
 * when the browser cannot reach the router any more. */
const name = 'kahaf_customer', bridge = 'br-kcustomer', zone = 'kcustomer';

function number(text) {
	const parts = String(text || '').split('.');
	if (parts.length !== 4 || parts.some(one => !/^(0|[1-9][0-9]{0,2})$/.test(one) || +one > 255))
		return null;
	return parts.reduce((all, one) => all * 256 + (+one), 0);
}

function list(value) {
	return Array.isArray(value) ? value : value ? String(value).split(/\s+/) : [];
}

return baseclass.extend({
	/* The settings as the router has them now, for a later comparison. The page
	 * can be hours old, and another tab may have moved a socket meanwhile. A
	 * list written from old settings would put it back into the owner's network. */
	fresh: function() {
		const configs = [ 'network', 'firewall', 'dhcp', 'wireless', 'kahaf' ];
		uci.unload(configs);
		return Promise.all(configs.map(one => one === 'wireless' ? L.resolveDefault(uci.load(one)) : uci.load(one)))
			.then(() => JSON.stringify(configs.map(one => uci.sections(one))));
	},

	/* Runs work and saves, only while the router still has these settings. */
	unchanged: function(settings, info, work) {
		return this.fresh().catch(() => null).then(now => {
			const wrong = now === settings ? work() :
				_('The settings were changed somewhere else, or could not be read. Nothing was saved. Close this window and open it again.');
			info.replaceChildren(wrong || '');
			return wrong ? undefined : this.apply();
		});
	},

	exists: function() {
		return uci.get('network', name) != null;
	},

	bridgeOf: function(device) {
		return uci.sections('network', 'device').find(one => one.name === device && one.type === 'bridge');
	},

	/* Every socket that is in a bridge now. The internet socket is not. */
	ports: function() {
		return uci.sections('network', 'device').filter(one => one.type === 'bridge' && one.name !== bridge && one.name !== 'br-kguest')
			.reduce((all, one) => all.concat(list(one.ports).filter(port => /^[a-zA-Z0-9._-]{1,15}$/.test(port))
				.map(port => ({ port: port, section: one['.name'], bridge: one.name }))), []);
	},

	/* Devices on the internet side of the firewall. Neither the panel nor the
	 * customers belong there. */
	outside: function() {
		return uci.sections('firewall', 'zone').filter(one => one.name === 'wan').reduce((all, one) => all.concat(list(one.network)), [])
			.map(one => uci.get('network', one, 'device')).filter(one => one);
	},

	/* The firewall zone of the owner's own network, or null when it is not clear. */
	own: function() {
		const management = uci.get('kahaf', 'main', 'management');
		const names = management ? uci.sections('network', 'interface').filter(one => one.device === management).map(one => one['.name']) : [ 'lan' ];
		const found = uci.sections('firewall', 'zone').filter(one => one.name && one.name !== 'wan' && one.name !== zone &&
			list(one.network).some(network => names.includes(network)));
		return found.length === 1 ? found[0].name : null;
	},

	/* Only radios that are on already. Switching one on here would also start
	 * whatever else is on it, and that is an open network after a reset. */
	radios: function() {
		const seen = {};
		return uci.sections('wireless', 'wifi-device').filter(one => one.disabled !== '1' &&
			(one.band === '2g' || one.band === '5g') && !seen[one.band] && (seen[one.band] = true));
	},

	/* The first network of 256 addresses that nobody here uses. */
	vacant: function(addresses) {
		const used = addresses.map(one => number(one.address));
		uci.sections('network', 'interface').forEach(one => list(one.ipaddr).forEach(text => used.push(number(text.split('/')[0]))));
		for (let i = 0; i < 256; i++) {
			const base = number('10.66.%d.0'.format(i));
			if (!used.some(one => one !== null && Math.floor(one / 256) === base / 256))
				return '10.66.%d.1'.format(i);
		}
		return null;
	},

	/* Null, or why this router needs the work by hand. */
	refusal: function() {
		if (this.exists())
			return _('The customer network exists already.');
		if (uci.sections('network', 'bridge-vlan').length)
			return _('This router uses VLANs on its bridge. Create the customer network under Network → Interfaces, then choose it here.');
		if (!uci.sections('firewall', 'zone').some(one => one.name === 'wan'))
			return _('The firewall has no zone with the name wan. Create the customer network under Network → Interfaces, then choose it here.');
		if (uci.sections('firewall', 'zone').some(one => one.name === zone) || this.bridgeOf(bridge) ||
		    [ [ 'network', '_dev' ], [ 'dhcp', '' ], [ 'firewall', '' ], [ 'firewall', '_wan' ], [ 'firewall', '_own' ], [ 'firewall', '_dhcp' ], [ 'firewall', '_dns' ],
		      [ 'firewall', '_page' ], [ 'wireless', '2' ], [ 'wireless', '5' ] ].some(one => uci.get(one[0], name + one[1]) != null))
			return _('Parts of an earlier customer network are still there. Remove them first.');
		return null;
	},

	/* Writes the sockets of one bridge. LuCI cannot save an empty list. */
	give: function(section, ports) {
		if (ports.length)
			uci.set('network', section, 'ports', ports);
		else
			uci.unset('network', section, 'ports');
	},

	/* The sockets of an existing customer network and the ones that could join
	 * it. A socket that leaves goes to the bridge of the owner's network. */
	present: function() {
		const own = list(uci.get('network', name + '_dev', 'ports')), others = this.ports();
		const home = this.bridgeOf(uci.get('kahaf', 'main', 'management')) || this.bridgeOf((others[0] || {}).bridge) || this.bridgeOf('br-lan');
		return { own: own, others: others, home: home && home.name !== bridge ? home : null };
	},

	/* Whether customers can still arrive without any socket. */
	wireless: function() {
		return uci.sections('wireless', 'wifi-iface').some(one => list(one.network).includes(name) && one.disabled !== '1');
	},

	move: function(now, wanted) {
		if (!wanted.length && !this.wireless())
			return _('Choose at least one socket. This network has no Wi-Fi.');
		const back = now.own.filter(port => !wanted.includes(port)), taken = now.others.filter(one => wanted.includes(one.port));
		if (!back.length && !taken.length)
			return _('Nothing was changed.');
		if (back.length && !now.home)
			return _('No bridge of your own network was found for the socket. Change it under Network → Interfaces.');
		if (taken.length && taken.length === now.others.length && !back.length)
			return _('Leave at least one socket for your own network.');
		taken.forEach(one => this.give(one.section, list(uci.get('network', one.section, 'ports')).filter(port => port !== one.port)));
		if (back.length)
			this.give(now.home['.name'], list(uci.get('network', now.home['.name'], 'ports')).concat(back));
		this.give(name + '_dev', now.own.filter(port => wanted.includes(port)).concat(taken.map(one => one.port)));
		return null;
	},

	apply: function() {
		return uci.save().then(() => {
			ui.hideModal();
			ui.changes.apply(true);
		});
	},

	/* Only new sections, and the chosen sockets leave their old bridge. */
	stage: function(choice) {
		const home = this.own(), add = (config, type, section, options) => {
			uci.add(config, type, section);
			Object.keys(options).forEach(key => uci.set(config, section, key, options[key]));
		};
		choice.ports.forEach(chosen => {
			this.give(chosen.section, list(uci.get('network', chosen.section, 'ports')).filter(port => port !== chosen.port));
		});
		add('network', 'device', name + '_dev', Object.assign({ name: bridge, type: 'bridge', bridge_empty: '1' },
			choice.ports.length ? { ports: choice.ports.map(one => one.port) } : {}));
		add('network', 'interface', name, { device: bridge, proto: 'static', ipaddr: choice.address, netmask: '255.255.255.0' });
		/* Without force OpenWrt gives out no addresses while another router there does. */
		add('dhcp', 'dhcp', name, { interface: name, start: '20', limit: '230', leasetime: '12h', force: '1' });
		add('firewall', 'zone', name, Object.assign({ name: zone, network: [ name ], input: 'REJECT', output: 'ACCEPT', forward: 'REJECT' },
			home ? { masq: '1' } : {}));
		add('firewall', 'forwarding', name + '_wan', { src: zone, dest: 'wan' });
		/* The owner opens the pages of customer routers, never the other way round.
		 * Through masq they see this router as the visitor. So a customer router can
		 * allow this one address only, and it also answers while its plan is over. */
		if (home)
			add('firewall', 'forwarding', name + '_own', { src: home, dest: zone });
		add('firewall', 'rule', name + '_dhcp', { name: 'Customer-DHCP', src: zone, proto: 'udp', family: 'ipv4', dest_port: '67', target: 'ACCEPT' });
		add('firewall', 'rule', name + '_dns', { name: 'Customer-DNS', src: zone, proto: 'tcp udp', dest_port: '53', target: 'ACCEPT' });
		add('firewall', 'rule', name + '_page', { name: 'Customer-Page', src: zone, proto: 'tcp', family: 'ipv4', dest_port: uci.get('kahaf', 'main', 'portal_port') || '8080', target: 'ACCEPT' });
		if (choice.ssid)
			this.radios().forEach(radio => add('wireless', 'wifi-iface', '%s%s'.format(name, radio.band.charAt(0)), { device: radio['.name'],
				mode: 'ap', network: name, ssid: choice.ssid, encryption: 'sae-mixed', key: choice.key, isolate: '1' }));
		uci.set('kahaf', 'main', 'customer', bridge);
		uci.set('kahaf', 'main', 'customer_address', choice.address);
	},

	/* What the owner typed, or a text that says what is wrong. */
	check: function(choice, all) {
		if (!choice.address)
			return _('No free address range was found.');
		if (!choice.ports.length && !choice.ssid)
			return _('Choose at least one socket or a Wi-Fi name.');
		if (choice.ports.length && choice.ports.length === all.length)
			return _('Leave at least one socket for your own network.');
		if (choice.ssid) {
			if (new TextEncoder().encode(choice.ssid).length > 32 || /[\x00-\x1f\x7f]/.test(choice.ssid))
				return _('The Wi-Fi name can have 32 bytes at most.');
			if (!/^[ -~]{8,63}$/.test(choice.key))
				return _('The Wi-Fi password needs 8 to 63 plain characters.');
		}
		return null;
	},

	box: function(port, on) {
		return E('input', { 'type': 'checkbox', 'data-port': port, 'checked': on ? '' : null });
	},

	refuse: function(title, why) {
		ui.showModal(title, [ E('p', {}, [ why ]), E('div', { 'class': 'right' },
			E('button', { 'class': 'btn', 'type': 'button', 'click': () => ui.hideModal() }, _('Back'))) ]);
	},

	edit: function() {
		return this.fresh().then(settings => this.showEdit(settings));
	},

	/* The sockets of the network that exists already. */
	showEdit: function(settings) {
		if (!this.exists())
			return this.refuse(_('Change customer sockets'), _('The customer network is not there any more. Reload this page.'));
		const now = this.present(), names = now.own.concat(now.others.map(one => one.port)).sort();
		const boxes = names.map(port => this.box(port, now.own.includes(port)));
		const info = E('p', { 'id': 'kahaf-customer-info', 'role': 'status' });
		const save = () => this.unchanged(settings, info, () => this.move(now, names.filter((port, i) => boxes[i].checked)));
		ui.showModal(_('Change customer sockets'), [
			E('p', {}, _('A ticked socket belongs to the customers. The others belong to your own network.')),
			E('div', {}, names.map((port, i) => E('label', { 'style': 'display:block' }, [ boxes[i], ' ', port ]))),
			E('p', {}, _('Do not tick the socket that this computer uses. A device on a socket that returns to your network can reach your own devices.')),
			E('p', {}, _('If this page cannot reach the router afterwards, the router goes back to the present settings after 90 seconds.')),
			info,
			E('div', { 'class': 'right' }, [ E('button', { 'class': 'btn', 'type': 'button', 'click': () => ui.hideModal() }, _('Back')), ' ',
				E('button', { 'class': 'btn cbi-button-positive', 'type': 'button', 'click': ui.createHandlerFn(this, save) }, _('Apply')) ])
		]);
	},

	open: function(addresses) {
		return this.fresh().then(settings => this.showOpen(settings, addresses));
	},

	showOpen: function(settings, addresses) {
		const refusal = this.refusal();
		if (refusal)
			return this.refuse(_('Create customer network'), refusal);
		const back = E('button', { 'class': 'btn', 'type': 'button', 'click': () => ui.hideModal() }, _('Back'));
		const all = this.ports(), radios = this.radios(), address = this.vacant(addresses);
		const boxes = all.map(one => this.box(one.port, false));
		const ssid = E('input', { 'type': 'text', 'class': 'cbi-input-text', 'maxlength': '32', 'id': 'kahaf-customer-ssid', 'autocomplete': 'off' });
		const key = E('input', { 'type': 'password', 'class': 'cbi-input-text', 'maxlength': '63', 'id': 'kahaf-customer-key', 'autocomplete': 'new-password' });
		const info = E('p', { 'id': 'kahaf-customer-info', 'role': 'status' });
		const create = () => {
			const choice = { address: address, ports: all.filter((one, i) => boxes[i].checked), ssid: ssid.value, key: key.value };
			const wrong = this.check(choice, all);
			if (wrong)
				return info.replaceChildren(wrong);
			return this.unchanged(settings, info, () => {
				this.stage(choice);
				key.value = '';
			});
		};
		ui.showModal(_('Create customer network'), [
			E('p', {}, _('Customers get their own network. They reach the internet, but not your network, this page or the admin panel. From your network you can open the pages of their routers.')),
			E('div', { 'class': 'cbi-value' }, [ E('label', { 'class': 'cbi-value-title' }, _('Sockets for customers')),
				E('div', { 'class': 'cbi-value-field' }, all.length ? all.map((one, i) => E('label', { 'style': 'display:block' }, [ boxes[i], ' ', one.port ])) :
					_('No socket was found that can be moved.')) ]),
			E('p', {}, _('Do not choose the socket that this computer uses, or one with your own equipment. A chosen socket leaves your network at once.')),
			radios.length ? E('div', { 'class': 'cbi-value' }, [ E('label', { 'class': 'cbi-value-title', 'for': 'kahaf-customer-ssid' }, _('Customer Wi-Fi name')),
				E('div', { 'class': 'cbi-value-field' }, [ ssid, E('div', { 'class': 'cbi-value-description' }, _('Leave empty for no Wi-Fi.')) ]) ]) : '',
			radios.length ? E('div', { 'class': 'cbi-value' }, [ E('label', { 'class': 'cbi-value-title', 'for': 'kahaf-customer-key' }, _('Password')),
				E('div', { 'class': 'cbi-value-field' }, key) ]) :
				E('p', {}, _('Wi-Fi is off. To offer it to customers, switch it on first under Network → Wireless, and give your own Wi-Fi a password.')),
			E('p', {}, [ _('Router address there: %s. Devices get their addresses automatically.').format(address || '-') ]),
			E('p', {}, _('If this page cannot reach the router afterwards, the router goes back to the present settings after 90 seconds.')),
			info,
			E('div', { 'class': 'right' }, [ back, ' ',
				E('button', { 'class': 'btn cbi-button-positive', 'type': 'button', 'click': ui.createHandlerFn(this, create) }, _('Create and apply')) ])
		]);
	}
});
