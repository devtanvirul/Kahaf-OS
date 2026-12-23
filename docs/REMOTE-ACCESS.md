# Remote access review
Kahaf OS opens nothing to the internet and contains no remote access. This is the default and there is no switch for it.

- The panel listener is bound to the management device and its one address. A connection that arrives on another device, including a ZeroTier or WireGuard device, does not reach it, even when the firewall would let it in. The customer device is refused as well.
- The customer page is bound to the customer device.
- The helpers behind both only have local sockets.
- The clean-install guest checks that nothing else listens and that no ZeroTier configuration exists, also after an upgrade.

ZeroTier was reviewed as an option for the owner and is not part of the package. It would need three things that only the owner can decide: a third party that relays and authenticates devices, a firewall zone that can reach the router, and a second panel address with its own certificate. Until the owner asks for it, the row in the delivery matrix stays open on purpose. If it is added, it must be off by default, need its own confirmation, admit only chosen devices, and keep working independently of customer rules.

Installing ZeroTier by hand does not expose the panel. It can expose LuCI and SSH, depending on the firewall zone the owner gives it.
