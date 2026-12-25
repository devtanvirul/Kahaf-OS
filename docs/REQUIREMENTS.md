# Feature contract
Owner clarification, 2026-12-22. Use English for administrator controls, navigation, errors and confirmations. Keep the customer portal in Bengali. Preserve entered customer data, Bengali names and the frozen v7.3 reference. This supersedes older plans for Bengali administrator controls.
Keep v7.3 as the detailed interaction reference. UI version and firmware release are independent.
1. Setup and overview — DHCP or PPPoE, static option, port roles, Wi-Fi setup, health graphs and clickable counts. Persist light, dark and system themes. Mobile drawer, bottom navigation and developer attribution.
2. Customers — manual MAC approval, history picker, auto-colons, multiple devices, replace MAC retaining account usage, manual expiry, block, Free plan, device cap, daily totals, portal preview, searchable status and selection. Unknown customer MAC gets no Internet.
3. Devices — Online, History, Unassigned, AP filter, separate Internet and local presence, last date/time, wired DHCP and WISP router identity. Report unknown AP when unavailable. NAT can hide downstream devices.
4. Billing — monthly fee, credit, advance, amount/month conversion, correction, reversal, 5-day default, 7 days, unlimited and custom grace. Record manually. No SMS, automated payment, Cloudflare or external hosting dependency.
5. Traffic — device, account and router download/upload, day/week/month/year, bounded history, independent up/down unlimited, 10/20/25/50/100 Mbps or custom. Test counter resets and offload.
6. Portal — active customers bypass. Grace keeps access with a notice once per billing transition. Expired customers get a local bill page with limited access. Preserve notice state across reboot. Editable Bengali text, monthly fee, support phone and optional customer phone. Offer a direct local URL. Never intercept HTTPS. Automatic pop-up depends on client OS and topology.
7. Network — personal/recovery independent of billing. Proposed defaults LAN1/2 customer and LAN3/4 personal. Never apply defaults blindly to a live installation. Home, Customer and Guest profiles with independent 2.4 and 5 GHz SSIDs/security, channel and power, Wi-Fi 6 where supported. Hide password on Open.
8. System — authenticated administration, optional ZeroTier disabled initially, scheduled reboot, switch Kahaf/OpenWrt policy without losing records. No remote management by default.
9. Database — backup, restore, scoped cleanup, single and bulk deletion with impact confirmation. Deleting a receipt is distinct from reversing payment.
10. Router tests — verify actual access, DNS, AP, direct and downstream router behavior. Clearly label simulations.
11. Firmware — local updates, compatibility checks and recovery. Retain Kahaf software after factory reset in integrated images. Never imply reset retains customer data.

## Delivery matrix

Updated 2026-12-23 from the source tree and package recipe. "Packaged" means present in the installable APK. "Lab" means tested only in disposable builds. Nothing here is verified on hardware.

| # | Packaged | Lab only | Missing | Next step |
| --- | --- | --- | --- | --- |
| 1 Setup and overview | First setup, password reset and certificate renewal from LuCI (0.23.0), customer network with sockets and Wi-Fi from LuCI (0.26.0), later change of the sockets (0.29.0), pages of customer routers from the owner's network (0.47.1), sign-in, overview with router, links and account counts, themes (0.9.0), health lines (0.17.0), reminder before the certificate ends (0.24.0), automatic renewal (0.44.0), own certificate authority (0.46.0), look of v7.3 with side menu, bottom bar and router card (0.33.0) | | | Physical test |
| 2 Customers | Create, edit, devices, plan, block, expiry, search, search in all accounts at once (0.32.0), single deletion (0.9.0), portal preview and deletion of selected customers (0.12.0), default off | | | Physical test |
| 3 Devices | Registered MAC bindings, online and unregistered devices on the customer network (0.9.0), last seen of registered devices (0.16.0), cable or Wi-Fi with port and filter (0.24.0), name of the customer on each registered device (0.51.0) | IPv6 observation | | Physical test |
| 4 Billing | Payment, correction, reversal, credit, grace, history, clock check, access enforcement (0.9.0, default off) | | | Physical test |
| 5 Traffic | Counters, daily store, reports, charts (0.8.0), history limit (0.12.0), deletion by date and customer (0.14.0), all customers together (0.17.0), two-hour parts of the last eight days (0.22.0), default off | | | Physical test |
| 5 Speed limits | Download and upload limit per customer (0.9.0, default off), fair sharing of the line with priority (0.20.0, default off, needs tc and HTB) | | | Physical test, packages in the image |
| 6 Portal | Bengali HTTP portal and grace notice (0.8.0, default off), opens by itself for blocked devices (0.18.0) and at each connection in the grace period (0.45.0, behind customer routers 0.49.0), one compact look for all its pages (0.52.0). IPv4 only on purpose: a blocked device has no IPv6, so it always arrives over IPv4 | | | Test with real phones |
| 7 Network | Customer Wi-Fi name, security, password and state with automatic return (0.10.0, default off), channel, mode and power of its radios and separated devices (0.19.0), guest Wi-Fi with its own network (0.21.0, default off), personal Wi-Fi and the country BD with its channels (0.47.0), pages of customer routers through ZeroTier (0.48.0, default off), customer DHCP range and lease (0.11.0, default off), other address servers blocked and named (0.50.0), internet connection by DHCP, PPPoE or fixed address (0.13.0, default off), MAC address (0.27.0) and VLAN (0.30.0) for the provider | Mode transitions | | Physical test |
| 8 System | Password recovery, sessions, service control (0.10.0, default off), planned restart (0.11.0, default off), Kahaf and plain OpenWrt mode (0.15.0) | Mode switch with queues | ZeroTier for the panel (0.38.0, default off) and LuCI (0.43.0, default off), see [REMOTE-ACCESS](REMOTE-ACCESS.md) | Owner's decision |
| 9 Database | Three rotating backups, encrypted download and import, impact review, restore with undo, receipt deletion (default off), kept by OpenWrt upgrades (0.28.0) | Paired traffic backup | | Decide if traffic needs a backup |
| 10 Router tests | Connection check of one device with real evidence (0.25.0) | Namespace and guest tests | Physical tests | Task 04, then [the bench plan](BENCH.md) |
| 11 Firmware | Stock image check script | | Kahaf image, reset retention | Phase 12 gate |
