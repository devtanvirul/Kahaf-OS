# The look since 0.71.0

Asked for by the owner on 2027-01-02, shown as an emulator the same evening and approved with changes. Pages, buttons, rules and data are those of 0.70.0.

- One picture for the Overview, the heads of the pages, the sign-in, the customer pages and their previews: a satellite sends waves to a dish, a line brings them to a house. It changes with the time of day in Dhaka (night, morning, afternoon). When the internet line is down, or a customer has no internet, the waves turn red and are lost on the way.
- Sums and parts of the router have a colour each (`data-hue`).
- The warning about another router on the customer network is one line that opens on a tap (`host/foreign.js`).
- The customer page no longer names the sites that stay open after expiry, by wish of the owner. They stay open as before. The four texts of that list keep their numbers in `policy/words.h` (group `G_GONE`), because numbers are stored. Two of them still name the ways to pay.

## What is where
- `host/look/`: seven pictures and four fonts, about 580 KB together. `openwrt/stage.sh` takes them, the package puts them into `/usr/share/kahaf/look`.
- `native/look.h`: the list of these files. The panel (`native/panel/https.c`) and the customer page (`portal/portal.c`) give out the names of this list and nothing else. Browsers keep them for 30 days, so **a changed picture needs a new name**.
- `host/lux.css`: the look of the panel. `openwrt/stage.sh` puts the older styles in `@layer river` and adds this file after them, so an unlayered rule here always wins. `!important` works the other way round: inside the layer it beats one outside. One line for each CSS comment.
- `host/art.js`: icons, mark, chart colours and `signalView()`, the picture. `host/live.js` draws the speed graph on its own pane of glass.
- `policy/portal_page.c` and `policy/beam.h`: the same picture and fonts on the customer page. No script. `tests/scene.py` compares both pictures, the movements, the list and the folder.

## Limits
- The Content-Security-Policy of the panel and of the customer page allows pictures and fonts from the router itself, nothing from elsewhere.
- One customer page loads three pictures and the fonts, about 300 KB, once. They go out with `sendfile`, without a copy in memory. A page without them is complete: the colours and the texts do not wait for a picture.
- The customer page serves up to 96 connections, 16 for one device. It was 48 and 8.
- The page works while a device has no internet: everything comes from the router's own address.

## Licences
Plus Jakarta Sans, Anek Bangla and Hind Siliguri (the taka sign only): SIL OFL 1.1, text in `host/look/OFL.txt`, which also goes on the router. Lucide icons: ISC. The pictures are our own, rendered in Blender.

## Tests
`tests/scene.py` the picture and its files. `tests/wire.py` (from `tests/billing_panel.sh`) and `tests/portal/service.py` every file byte for byte, with its headers, and the refusal of other names. `tests/live_panel.sh` every page at eight widths from 320 to 1440 px. `tests/river.cjs` the limits of the three times.

Not tested: the real router, a real phone and its sign-in window, many real phones at once.

## Going back
0.70.0 reads the same records. Nothing has to be done first.

A ring always has a light tone of its own colour as its track, never grey or black: asked for by the owner on 2027-01-02.
