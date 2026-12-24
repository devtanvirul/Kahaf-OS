# Remote access
Off by default. The owner can reach the admin panel from outside through their own ZeroTier network. Asked for by the owner on 2026-12-23. Not tested on the owner's router, and no second device has come in through a real ZeroTier network yet. ZeroTier 1.16.2, the version in the pinned package feed, was built here once and started with the original start script of the package and our settings, on a private controller of its own: the network refused it, approved it, and gave `ztkahaf` its address.

## What it opens
- One more listener of the panel, TCP 8443, bound to the interface `ztkahaf` and the address that ZeroTier gave this router. It has a certificate and a key of its own in /etc/kahaf/remote/tls. The panel in the private network does not depend on it.
- A firewall zone `kremote` for that interface with input and forward on REJECT, and one rule for TCP 8443. SSH, the private network and the customer network are not reachable through it. The web pages of customer routers are, once the owner turns that on in the panel, see [Customer routers from outside](../openwrt/SERVICE.md#customer-routers-from-outside). LuCI is not either, unless the owner opens it, see below.
- No port on the internet side. ZeroTier works with outgoing UDP. Its request to an upstream router to open a port (UPnP, NAT-PMP) is switched off, and it leaves the bridges of the router alone.
- ZeroTier has a control port of its own, TCP 9993. It answers only this router, and the zones of the customers, the internet and ZeroTier reject it.
- It accepts no default route, no public routes and no name servers from the ZeroTier network. Private routes that the owner enters there are accepted, so enter none for a network that this router uses.

## Who gets in
ZeroTier admits only devices that the owner approved on the page of the network, as long as the network is private there. Then the owner password is needed as at home. Use a long one: the panel accepts six characters. ZeroTier Inc. relays and authenticates, which is the third party of this solution. Its free plan is for personal use only, the plan for a business is a paid one (checked on 2026-12-23, https://www.zerotier.com/pricing).

## Switching on
LuCI, Services, Kahaf OS, line 5 "Panel from outside". Every step has one button.
1. System, Software: install `zerotier`. It needs about ten packages and memory for one more program, so look at the free memory before and afterwards.
2. "Set up", enter the Network ID, "Save and apply". LuCI takes this back when the router cannot be reached.
3. "Connect". The helper removes the public example network "earth" of the package, joins the owner's network and shows the number of this router.
4. Approve that number at ZeroTier.
5. "Create certificate". The link and the fingerprint appear. The router renews it by itself later, see openwrt/HTTPS.md.

"Turn off" stops the listener and ZeroTier at once and keeps the Network ID. If ZeroTier gives the router another address, line 5 asks for a new certificate. A router with another ZeroTier network, or with a firewall zone that covers all ZeroTier interfaces, is refused.

## LuCI through the same network
Asked for by the owner on 2026-12-24. Closed by default, and not a part of the steps above. Line 6 "OpenWrt (LuCI) from outside" opens it after a confirmation and shows the link, "Turn off" closes it at once.
- What opens: a second web server for LuCI, `/etc/init.d/kahaf-luci`, on the ZeroTier address of this router, TCP 8444, HTTPS only, with the certificate of the panel from outside. LuCI at home keeps its own server and does not notice.
- Who reaches it: only devices behind `ztkahaf`. The socket is bound to the ZeroTier address, the zone `kremote` gets one more rule `Kahaf-LuCI-ZeroTier`, and an nftables table `kahaf_luci` refuses the port to every other interface, also when somebody opens a zone by mistake. Nothing opens on the internet side. Customers and SSH stay out.
- What it needs: line 5 running, the zone `kremote` as we wrote it, and a password of the router. LuCI asks for no password when root has none, so without one the switch is refused, and the service does not start after a restart either.
- What closes it: "Turn off" in line 6, "Turn off" in line 5, or another Network ID. The switch is saved and survives a restart. The service then waits until ZeroTier has its address.
- What is behind it: everything that LuCI can do. ZeroTier admits only approved devices, and LuCI has no limit on wrong passwords, so the router password has to be long.

A wrong network change from outside can cut the owner off. LuCI's own protection works there as at home: after "Save & Apply" the browser has to reach the router again within 90 seconds, or the router takes the change back. "Apply unchecked" skips that, so never use it from outside. The page says both before it opens LuCI. Changes that take ZeroTier itself or its zone away are covered too, as long as they go through "Save & Apply".

## After a restart of the router
The start script of the package zerotier copies our folder /etc/kahaf-zerotier to /var/lib, which OpenWrt does not create at boot. Without it ZeroTier joins under another interface name and with its default settings, and the panel would not be reachable from outside. `/etc/init.d/kahaf-tunnel` creates the folder before that. Both cases were seen with the real program. Test: tests/init.sh.

## Without it
The listener is bound to the management device and its one address. A connection that arrives on another device does not reach it, even when the firewall would let it in. The customer page is bound to the customer device, the helpers have local sockets only. The web server of LuCI at home listens on every address of the router, as OpenWrt sets it up; the zone `kremote` rejects its ports. The clean-install guest checks that nothing else listens and that no ZeroTier configuration exists, also after an upgrade.

## Tests and rollback
tests/setup_page.sh (join, approval, certificate, listener, turning off), tests/init.sh, tests/luci_remote.cjs and the LUCI stage of the clean-install lab, where the real fw4 reads the zone and a browser signs in to LuCI through a stand-in for the tunnel, saves a setting with LuCI's own confirmation and closes LuCI again, while the port is refused from the customer and the private side. Rollback: "Turn off" in line 6 and line 5, remove the zone `kremote` and the rule `Kahaf-Panel-ZeroTier` in Network, Firewall, then remove the package zerotier or install 0.37.0.
