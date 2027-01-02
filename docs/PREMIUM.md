# Super-premium look, a design draft on top of 0.70.0

Shown to the owner as an emulator on 2027-01-02. Not released, not run on a router.
Pages, buttons and data are those of 0.70.0. After the owner's first look, the same evening:
- The customer page no longer names the apps that stay open after expiry. They stay open as before. The four texts of that list keep their numbers in `policy/words.h` (group `G_GONE`), because numbers are stored; two of them still name the ways to pay.
- The warning about another router is one line that opens on a tap (`host/foreign.js`).
- The customer page shows a satellite, a dish and a house that gets internet. Without internet the waves turn red and are lost on the way.
- Sums and parts of the router have a colour each (`data-hue`).

## What is where
- `host/lux.css`: the new look. `openwrt/stage.sh` puts the older styles in `@layer river` and adds this file after them, so an unlayered rule here always wins. `!important` works the other way round: inside the layer it beats one outside. One line for each CSS comment.
- `host/art.js`: icons, mark, chart gradients and `riverView()`, the three picture layers (far, boat, near). `host/live.js` draws the speed graph on its own pane of glass.
- `policy/portal_page.c`: the customer page with the same fonts. Its picture is in `policy/beam.h`: two rendered pictures, a satellite, and lines that CSS moves. No script. `signalView()` in `host/art.js` and the rules in `host/lux.css` draw the same one for the panel; change both together.

## Left to do before a release
1. Serve `/scene/{far,near,boat,sky,home}-{night,morning,afternoon}.webp`, `/scene/sat.webp` (about 1.3 MB; one customer page loads about 150 KB of them) and `/font/{latin,bangla-500,bangla-700,taka}.woff2` (about 130 KB) from the panel and from the portal. The branch does not hold these files; they are in the project folder under `demo/source-lux/assets`, with the Blender scripts beside them. Until then the pictures are missing outside the emulator.
2. Let the portal's Content-Security-Policy load pictures and fonts from the router itself (`img-src 'self'; font-src 'self'`), and check the panel's. Check that the captive-portal window of Android and iOS opens them while the customer has no internet, and how fast the router serves them to many phones at once. Smaller pictures for the portal may be needed.
3. Check the firmware size on the WR3000S.
4. `policy/landscape.h`, `tests/landscape.py` and `docs/RIVER.md` still describe the drawn river. Remove or rewrite them.
5. Run the whole of `checks.yml`. Browser tests of the panel and portal that look for the drawn river need the new one. Then a real router.

## Licences
Plus Jakarta Sans, Anek Bangla and Hind Siliguri (the taka sign only): SIL OFL 1.1. Lucide icons: ISC. The scene is our own.

## Checked so far
`tests/check.sh`, `tests/billing.sh`, `tests/browser.sh` and the C part of `tests/portal_service.sh` pass. `tests/portal` was changed where it expected the old drawing, two colours and the list of open apps. The browser part of `tests/portal_service.sh` did not run here, because Playwright for Python is not installed. In the emulator, 13 pages were compared with 0.70.0 at 360 and 1440 px: no control is missing, and nothing runs over the side at 360, 820 and 1440 px.

## Going back
Revert the commit. No data, setting or file format changes.
