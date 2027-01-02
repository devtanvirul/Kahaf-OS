# The Ridge look and live speeds · 0.55.0

> History. Since 0.71.0 the panel and the customer page have the look of [PREMIUM.md](PREMIUM.md). The drawn picture, policy/landscape.h and tests/landscape.py are gone, git has them.

The owner approved the file Kahaf-OS-Ridge.html and a picture of the customer page on 2026-12-26. The file is a demo that runs in the browser with invented data. This page says what became of every part of it, that nothing of 0.54.0 was lost, and what was measured.

## Features

"Kept" means that the function of 0.54.0 is there with the same rules and records, in the new look.

| Part | 0.54.0 | Ridge file | 0.55.0 |
| --- | --- | --- | --- |
| Sign-in, first setup, "Stay signed in", password reset | Yes | Sign-in and setup without a router | Kept, first setup and password reset stay in LuCI |
| Router, version, lines, uptime, load, memory, storage, temperature, certificate | Yes | Invented values | Kept, real values, "Unavailable" when the router reports none |
| Counters that open the filtered page | Yes | Yes | Kept, more of them |
| Live speed of the line with graph, average, peak | No | Random numbers | New, measured |
| Speed of every customer, sorted five ways | No | Random numbers | New, measured |
| Router traffic by day, week, month, year | On Usage | Overview | On both |
| Top customers of the period | Today | Yes | New for every period |
| Customers that need attention with quick actions | Filter only | Yes | New on the Overview |
| Router health with limits | Yes | Simulated load with buttons | Kept, real values, no buttons |
| Customer card: speed, today's data, devices online, plan, edit, portal, pay | Part of it | Yes | Yes. All other actions of 0.54.0 stay under Billing history and Manage |
| Add, edit, plan, grace, free, block, delete, delete many | Yes | Yes | Kept |
| Several devices for one customer, limits, replace, detach | Yes, up to four and more | One MAC | Kept as in 0.54.0 |
| Speed limits and priority | Yes | No | Kept |
| Search in all accounts, state filter | Yes | Yes | Kept, and the cards can be sorted |
| Devices online, registered but away, unassigned, last seen, approve, check | Yes | Part of it | Kept, with the speed of each registered device |
| Warning about other address servers | Yes | No | Kept |
| Payments, months, credit, correction, reversal, receipts, collection | Yes | Part of it | Kept |
| Texts of the customer pages, support phone, countdown | Yes | Yes | Kept |
| Backups: three copies, encrypted download, import, reviewed restore | Yes | JSON download | Kept |
| Usage reports, two-hour parts, deletion, history limit | Yes | Estimated two-hour parts | Kept. Nothing is estimated |
| Customer, personal and guest Wi-Fi, radios, DHCP, internet connection, customer routers from outside | Yes | Forms without a router | Kept with the confirmation within two minutes |
| Kahaf and plain OpenWrt mode, planned restart, services, fair sharing | Yes | Buttons | Kept |
| Monitoring settings | No | No | New on the System page |
| Database page | Yes | Yes | Kept |
| Portal preview of a real customer and of every state | One dialog | Page | Page and dialog |
| Router test | One device | Simulation | New page with real evidence. It changes nothing |
| Firmware update | In LuCI | Simulated check | New page: version, steps, SHA-256 of a file in the browser. LuCI installs |
| Quick find | No | Yes | New |
| Light, dark, system | Yes | Yes | Kept |
| LuCI, ZeroTier, certificates | Yes | No | Kept |

Only in the demo, left out on purpose: random speeds, six sample customers, the date switch, the switch that turns the internet off, "simulate join" and "simulate traffic", the health buttons, firmware checks without a file, demo passwords, the database in the browser's storage, and router test results that were not measured.

## Look

| Point | State |
| --- | --- |
| Colours, side menu, cards, pills, tabs, icons, logo | Taken from the file |
| Landscape with mountains, tower, river, trees, sun, birds, and the router | Same shapes, drawn as SVG by host/art.js. The router's body has flat colours where the file had gradients |
| Gradients | None. tests/live_checks.py looks at every element of every page |
| Phone: bottom bar, More, search button | As in the file |
| Customer page | As in the picture, for active, free, grace, expired, blocked and a device that is not registered. The landscape is in the page itself, 6.2 KB, so it shows without internet |
| Text colours in the light theme | Green, orange and grey are a shade darker than in the file. There, small text had 3.8 to 4.45 to 1 against its background; tests/billing_panel.sh asks for 4.5 |
| Different from the file | The menu says "Usage" as before, has "Backups", and "System" comes before "Database". Six small counters instead of four. Data shown by the demo without a source is not there |

## Where speeds come from

The collector of the data usage already has a counter in the kernel for every registered device and direction. While a page with speeds is open, it reads these counters at the chosen interval and leaves one sample in the runtime directory, which is memory. The billing program adds the bytes of the internet interface and answers the panel. Speed is `bytes × 8 ÷ (seconds × 1,000,000)` with the real time between two readings from a clock that never jumps.

- A counter that went back, a restart, a new device or a first reading gives "Waiting for data", never a guess.
- The internet line counts everything that passes the interface, so it is a little more than the sum of the customers: Ethernet headers, unregistered devices and the router's own traffic.
- With flow offloading, or without data usage collection, customer and device speeds are "Unavailable" with the reason. The panel never changes offloading.
- A customer's own router is one device. Devices behind it cannot be told apart. The same holds for "MAC" on the customer page.
- Paused pages, hidden tabs and pages without speeds ask for nothing.

## Measured

On a virtual x86 machine with 62 customers and 72 devices, 28 Mbps down and 3 Mbps up. The router's processor is slower. These numbers compare versions and settings, they do not predict the router.

| | 0.54.0 | 0.55.0 |
| --- | --- | --- |
| Script of the panel, compressed | 79,779 bytes | 99,612 bytes |
| Style of the panel, compressed | 7,978 bytes | 10,540 bytes |
| `billing`, stripped x86 | 182,488 bytes | 198,872 bytes |
| `traffic`, stripped x86 | 63,760 bytes | 67,856 bytes |
| `portal`, stripped x86 | 84,184 bytes | 92,376 bytes |
| Image, sysupgrade .bin | 13,086,996 bytes | 13,148,436 bytes, checked build of 234cf83 |
| Private memory: collector, billing, HTTPS | not measured | 0.9, 1.9 and 1.1 MB |

| Interval | Collector | Billing | HTTPS |
| --- | --- | --- | --- |
| No page open | 0.9 % | 0.0 % | 0.0 % |
| 1 s | 0.6 % | 0.0 % | 0.1 % |
| 3 s | 0.8 % | 0.1 % | 0.0 % |
| 5 s | 0.7 % | 0.0 % | 0.0 % |
| 10 s | 0.7 % | 0.0 % | 0.0 % |
| 30 s | 0.8 % | 0.0 % | 0.1 % |

Percent of one processor, over 9 to 31 seconds each. The collector's share comes from the test setup, which saves data usage every 4 seconds. The differences between the lines are noise. One answer with speeds is 1.6 KB, 3.2 KB as text. Four pages at once caused as many readings as one.

## Tests

`tests/live_panel.sh` speeds, settings, cadence, restart, the panel in Chrome. `tests/upgrade.sh` records from 0.54.0 and back. `tests/landscape.py` one picture for both. `tests/billing_panel.sh`, `tests/portal_service.sh` and the others as before, with the changed texts and colours.

Not tested by any of them: the real router and real phones.

Since 0.62.0 the picture is that of [WATERFRONT.md](WATERFRONT.md), and since 0.63.0 the layout and the colours are those of [RIVER.md](RIVER.md). The features and the live speeds described here are unchanged.
