# The waterfront look · 0.62.0

> History. Since 0.71.0 the panel and the customer page have the look of [PREMIUM.md](PREMIUM.md). The drawn picture, policy/landscape.h and tests/landscape.py are gone, git has them.

Never published. Its layout was replaced by [RIVER.md](RIVER.md) in 0.63.0. The picture, the three times and the packing described here are still in use.

The owner supplied this design on 2026-12-29 as a patch on 0.61.0 with two samples for a browser. It replaces the colours and the picture of [RIDGE.md](RIDGE.md). No feature, request, billing rule or record changed. The frozen emulator v7.3 is untouched.

## The picture

Two friends use the Wi-Fi on a bench beside a river, with a cable bridge, a sailing boat and a city. The sky, water, lights and sun or moon change with the time in Dhaka (UTC+6, no summer time):

| Scene | From | Until |
| --- | --- | --- |
| Morning | 06:00 | 15:59 |
| Afternoon | 16:00 | 18:59 |
| Night | 19:00 | 05:59 |

- host/art.js holds the paths, host/style.css the three colour sets. `python3 tests/landscape.py --write` makes policy/landscape.h from both for the customer page, and tests/landscape.py compares them.
- The panel looks at the clock of the browser once a minute and when the tab comes back. The customer page has no script: the router chooses one colour set for each answer from its own clock, so an open page changes with its next loading.
- Only paths and flat colours. No gradient, picture file, font or request.
- It does not depend on Light and Dark, which stay the owner's choice.

## What differs from the supplied patch

- "Sign out" was off the page between 801 and 860 px. The buttons for the theme show only their signs up to 1010 px now.
- "Needs attention" was cut at 320 and 1200 px, and the counters made the Overview wider than a phone while they said "Checking…".
- Leftover green boxes of the customer page follow the new colours: the bill above "টাকা পাঠিয়েছি", "Open after expiry", the guest button.
- The picture of the sign-in page ends above its lower line, so nobody loses the feet.
- Search on Devices in full width, Pause and Settings side by side, a short movement for the menu and dialogs, none with "reduce motion".
- The scripts are shortened with a fixed Terser and packed with a fixed Zopfli (openwrt/pack, versions and hashes named). The patch used Zopfli only where it happened to be installed. The image is not built without them.

## Decisions of the owner that it changes

- The picture filled the whole head of the customer page since 0.59.0. Here the name and the state stand on a navy strip above it, as in the supplied sample.
- The drawing of the router moved from the Overview to the sign-in page on wide screens. The way to the network settings is a button there.

"Kahaf OS" is still not written on the customer page, the panel is English and the customer page Bengali, and there is no gradient.

## The app

App 1.3.0 takes the colours over: mobile/app/res (bar, icon, start) and mobile/core/src/style.css (its own pages). Nothing else in it changed. The pages were looked at in a browser, the APK was not started on a phone.

## Measured

| | 0.61.0 | 0.62.0 |
| --- | --- | --- |
| Packed pages in the package, all nine files | 151,557 bytes | 134,332 bytes |
| Script of the panel, packed | 111,676 bytes | 95,269 bytes |
| Style of the panel, packed | 12,021 bytes | 12,247 bytes |
| Customer page, grace period, one answer | 11,859 bytes | 10,416 bytes |

The size of the .bin stands in the release and in [HANDOFF.md](../HANDOFF.md).

## Tests

tests/river.cjs checks the limits of the three times, tests/landscape.py the one picture, tests/live_checks.py every page at eight widths from 320 to 1440 px, tests/billing_panel.sh the contrast and every action, tests/portal_service.sh the customer pages. tests/billing_panel.sh and tests/live_panel.sh run with the shortened scripts in the checks.

Not tested: the real router and real phones.

## Rollback

Install 0.61.0. Records and settings are the same. In the source: revert the commit.
