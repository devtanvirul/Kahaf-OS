# Offline samples of the waterfront design

Two files for a browser, to look at the design without a router. Everything in them is made up. Nothing of this folder is staged for the package: openwrt/stage.sh names its files one by one, and tests/landscape.py checks that this folder is not among them. The design itself, its sizes and its tests: [docs/WATERFRONT.md](../docs/WATERFRONT.md). The older reference in `emulator/` stays as it is.

```sh
bash openwrt/pack/install.sh
node preview/build.mjs /tmp/Kahaf-OS.html
node preview/portal.mjs /tmp/Kahaf-Portal.html
```

- **Panel.** All script files of the packaged panel in their order, with a data adapter (demo.js) in place of the router. It opens on Overview. The bar at the top chooses the time of day for the picture. Changes, payments and router operations are not available in it.
- **Customer page.** Five states and the three times of day, drawn from the same picture and styles.
- Enter no private data. Reloading starts again. DEBUG_PREVIEW=1 leaves the script readable.
