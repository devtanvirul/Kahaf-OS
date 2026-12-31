# The whole system in one page

The billing program, the panel and the customer pages of the router, compiled for a browser with made-up customers. One HTML file, no server and no router. It opens a guide in Bengali, the panel of the owner and the phone of any customer. "পরের দিন" moves the clock by one day.

Nothing of this folder goes on the router (tests/landscape.py checks it). Enter no private data. Reloading starts again.

```sh
bash openwrt/pack/install.sh
bash preview/system/build.sh SQLITE_AMALGAMATION_FOLDER /tmp/out     # needs emscripten 3.1, OpenSSL headers
node preview/system/build.mjs /tmp/out /tmp/Kahaf-OS-demo.html
```

- **Real, unchanged:** the program that keeps the records, prices and receipts, the panel's requests and scripts, the customer pages, the decision who has internet, and the usage records.
- **Played by shim.c and helper.c:** the kernel, neighbour table, counters, clock, flash, part of libcrypto (fewer password rounds), and the root helper for Wi-Fi, addresses, restart and firmware. These prove nothing about a real router.
- **Not in it:** downloads of backups, the Telegram bot.
- scene.c holds the made-up customers. page.html holds the guide. It tells of one version, and build.mjs stops when the version changed, so that the guide is looked at.
