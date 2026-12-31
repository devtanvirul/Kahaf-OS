## What is new in @VERSION@

- **Opens in seconds over a slow link** such as ZeroTier on mobile data. With a made-up link of 200 ms the Overview is complete after 2.6 seconds instead of 28.9. Not measured on a real router yet.
- **Overview**: health of the router, today's tasks and what needs attention come first, and every box leads to the place where it is solved. The counts are much smaller.
- **Customers, Billing, Backups, Network, System** and the other pages: what you need every day first, settings and rare steps in parts of their own. The way back leads to the same place in the list.
- **Data of each device** in a period or since the records began, and usage charts with units, totals and a table.
- **Edits that are not saved** are named beside Save.
- **Customer page**: amount and QR in one screen, details fold. Your own texts are unchanged.
- **The look, the billing rules and all records stay.** No table or setting changed, tested with made-up customers from 0.54.0 to @VERSION@ and back.
- **App @APPVERSION@** is the same as before. There is nothing to install if you have it.
- **From 0.66.0**: the page **Firmware update** in the panel writes this file. It needs the **System page** switched on. **From 0.65.0 or older**: LuCI is needed one last time, and [the changes of 0.66.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.66.0) come with it.
- **Going back**: to 0.66.0 nothing has to be done first. For 0.65.0 see the notes of 0.66.0.

**What a billing backup does not hold:** the usage history, your texts of the customer pages, the Bangla QR, the password and the network settings. They stay on the router while **Keep settings** is on. The archive from LuCI (step 1 below) holds them too.

## Download

Take `@FILE@` from **Assets** below.

**Only for a Cudy WR3000S V1 that already runs OpenWrt 25.12 with the stock flash layout.** LuCI, **Status > Overview** must show the model "Cudy WR3000S v1". Not for any other model, not even another one by Cudy: it can break the router. Not for "(OpenWrt U-Boot layout)", and not for a router with Cudy's own software.

**Tested in an emulator only.** There was no report of this file on a real router when the release was made. Flash memory, radios and bootloader cannot be tested there. No warranty. A fresh start has every Kahaf OS switch off, and the file holds no password, key or customer record.

### Install
From 0.66.0 on, the page **Firmware update** in the panel does this. From an older version:

1. LuCI, **System > Backup / Flash Firmware > Generate archive**, and in the panel **Backups > Download**. Keep both files on a computer.
2. Connect the computer to a LAN port by cable. Keep Cudy's recovery file at hand.
3. On the same LuCI page press **Flash image…** and choose the file. Compare the SHA256 that LuCI shows with the one below.
4. Leave **Keep settings** on. Never use **Force upgrade**. Press **Continue** and leave the power on for five minutes.

All rules and the way back: [docs/IMAGE.md](https://github.com/devtanvirul/kahaf-os/blob/main/docs/IMAGE.md)

### The app
`@APP@` is the Android app for the owner of the router, for Android 10 or later. Install it on the phone, not on the router. It holds no address, code or password: the first time you type the address of your router and compare a code. Notifications need 0.58.0 or later on the router. [How to use it](https://github.com/devtanvirul/kahaf-os/blob/main/mobile/README.md)

What changed: [CHANGELOG](https://github.com/devtanvirul/kahaf-os/blob/@COMMIT@/CHANGELOG.md). The whole project in one file: [START-HERE](https://github.com/devtanvirul/kahaf-os/blob/main/START-HERE.md).

| | |
| --- | --- |
| File | `@FILE@` |
| SHA-256 | `@SHA256@` |
| App | `@APP@` |
| SHA-256 of the app | `@APPSHA@` |
| Built from | commit `@COMMIT@` |
| Built by | [run @RUN@](https://github.com/devtanvirul/kahaf-os/actions/runs/@RUN@), which is deleted after some time |

**Sources of the other parts.** The image contains OpenWrt and its packages under their own licenses, the Linux kernel under GPL-2.0 among them. `packages.txt` lists every package with its version. Their sources: [OpenWrt v25.12.6](https://github.com/openwrt/openwrt/tree/v25.12.6), the package feeds named in its `feeds.conf.default`, and [downloads.openwrt.org](https://downloads.openwrt.org/releases/25.12.6/targets/mediatek/filogic/). Kahaf OS itself is the source of this tag, built by `openwrt/image.sh`.
