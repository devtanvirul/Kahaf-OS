# Feature contract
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
