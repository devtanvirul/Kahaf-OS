'use strict';
'require baseclass';
'require uci';
'require ui';

/* The admin panel through the owner's own ZeroTier network. This part writes
 * the network number and a firewall zone that lets in the panel and nothing
 * else. The helper setup/main.c joins the network afterwards. */
const device = 'ztkahaf', zone = 'kremote', section = 'kahaf_remote';

function list(value) {
	return Array.isArray(value) ? value : value ? String(value).split(/\s+/) : [];
}

return baseclass.extend({
	fresh: function() {
		const configs = [ 'firewall', 'kahaf' ];
		uci.unload(configs);
		return Promise.all(configs.map(one => uci.load(one)));
	},

	/* Null, or why this router needs the work by hand. A zone for all ZeroTier
	 * devices would also let this one reach LuCI and SSH. */
	refusal: function() {
		const other = uci.sections('firewall', 'zone').find(one => one['.name'] !== section &&
			(one.name === zone || list(one.device).some(name => name === device || (/[+*]$/.test(name) && device.startsWith(name.slice(0, -1))))));
		return other ? _('The firewall zone %s already covers ZeroTier devices. Remove that device from it under Network → Firewall first.').format(other.name || '-') : null;
	},

	/* Our two sections, as they have to be. Whatever else is in them goes. */
	stage: function(network) {
		const write = (type, name, options) => {
			if (uci.get('firewall', name) != null)
				uci.remove('firewall', name);
			uci.add('firewall', type, name);
			Object.keys(options).forEach(key => uci.set('firewall', name, key, options[key]));
		};
		write('zone', section, { name: zone, device: [ device ], input: 'REJECT', output: 'ACCEPT', forward: 'REJECT' });
		write('rule', section + '_panel', { name: 'Kahaf-Panel-ZeroTier', src: zone, proto: 'tcp', family: 'ipv4', dest_port: '8443', target: 'ACCEPT' });
		/* LuCI and customer routers from outside are decisions of their own, for
		 * each network again. */
		[ '_luci', '_customers' ].forEach(one => {
			if (uci.get('firewall', section + one) != null)
				uci.remove('firewall', section + one);
		});
		uci.set('kahaf', 'main', 'remote_luci', '0');
		uci.set('kahaf', 'main', 'remote_network', network);
		uci.set('kahaf', 'main', 'remote', '1');
	},

	/* What the owner typed, or null. */
	number: function(text) {
		const id = String(text || '').trim().toLowerCase();
		return /^[0-9a-f]{16}$/.test(id) && id !== '8056c2e21c000001' ? id : null;
	},

	open: function() {
		return this.fresh().then(() => this.show());
	},

	show: function() {
		const title = _('Panel from outside');
		const back = E('button', { 'class': 'btn', 'type': 'button', 'click': () => ui.hideModal() }, _('Back'));
		const refusal = this.refusal();
		if (refusal)
			return ui.showModal(title, [ E('p', {}, [ refusal ]), E('div', { 'class': 'right' }, back) ]);
		const input = E('input', { 'type': 'text', 'class': 'cbi-input-text', 'maxlength': '40', 'id': 'kahaf-remote-network', 'autocomplete': 'off',
			'spellcheck': 'false', 'value': uci.get('kahaf', 'main', 'remote_network') || '' });
		const info = E('p', { 'id': 'kahaf-remote-info', 'role': 'status' });
		const save = () => {
			const id = this.number(input.value);
			if (!id)
				return info.replaceChildren(_('The Network ID has 16 characters, 0 to 9 and a to f. It is on the page of your network at ZeroTier.'));
			/* The page can be hours old. */
			return this.fresh().then(() => {
				const wrong = this.refusal();
				if (wrong)
					return info.replaceChildren(wrong);
				this.stage(id);
				return uci.save().then(() => {
					ui.hideModal();
					ui.changes.apply(true);
				});
			}).catch(() => info.replaceChildren(_('The settings could not be saved. Close this window and open it again.')));
		};
		ui.showModal(title, [
			E('p', {}, _('Your phone and computer reach the admin panel through your own ZeroTier network. Every device there needs your approval at ZeroTier. This LuCI page has a switch of its own and stays closed until you use it. SSH stays closed. The way to customer routers has its own switch in the admin panel, on the Network page.')),
			E('div', { 'class': 'cbi-value' }, [ E('label', { 'class': 'cbi-value-title', 'for': 'kahaf-remote-network' }, _('Network ID')),
				E('div', { 'class': 'cbi-value-field' }, input) ]),
			E('p', {}, _('Keep the network private at ZeroTier, and use a long owner password.')),
			info,
			E('div', { 'class': 'right' }, [ back, ' ',
				E('button', { 'class': 'btn cbi-button-positive', 'type': 'button', 'click': ui.createHandlerFn(this, save) }, _('Save and apply')) ])
		]);
	}
});
