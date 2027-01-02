## What is new in @VERSION@

- **Portal preview** and **Portal texts** in the panel show the customer page in its right colours and sizes. The page that customers see was right before and is the same.
- **From 0.70.0 or older** you also get [the changes of 0.71.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.71.0):
- **A new look for the whole panel and for the customer pages**, light and dark, on a phone and on a computer. Every page, button, rule and number is where it was. [More about it](https://github.com/devtanvirul/kahaf-os/blob/main/docs/PREMIUM.md)
- **A moving picture** on the Overview and on the customer pages: a satellite sends the internet to a dish, a line brings it to a house. It follows the time of day. Without internet the waves turn red.
- **The customer page no longer says which sites stay open after expiry.** They stay open as before.
- **The warning about another router** on the customer network is one line that opens on a tap.
- The router gives out the pictures and fonts itself. The customer page is complete without internet.
- **The setup guide in Bengali** is the PDF under **Assets**, and the same text is at the end of this page. Its pictures of the panel still show the look of 0.70.0. The buttons have the same names.
- **From 0.69.1 or older** you also get [the changes of 0.70.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.70.0): **Pay** and **Collect** take any amount for unpaid months. One rule changed there: with **Pay next month** the months without internet stay due.
- **From 0.69.0 or older**: after the update the browser shows the new LuCI page by itself.
- **From 0.68.0 or older** you also get [the changes of 0.69.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.69.0): a sealed copy of the whole router in your own Google Drive, twice a day, and one file that brings everything back. [How to](https://github.com/devtanvirul/kahaf-os/blob/main/docs/DRIVE.md)
- **From 0.67.0 or older** you also get [the changes of 0.68.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.68.0): the Overview in a new order and the data of today in the customer list.
- **From 0.66.0 or older** you also get [the changes of 0.67.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.67.0): every page easier to manage, and a much faster start over a slow link.
- **All records stay.** No table, setting or saved payment changed, tested with made-up customers from 0.54.0 to @VERSION@ and back.
- **App @APPVERSION@** is the same as before. There is nothing to install if you have it: it shows the new look by itself after the router has this version.
- **From 0.66.0**: the page **Firmware update** in the panel writes this file. It needs the **System page** switched on. **From 0.65.0 or older**: LuCI is needed one last time, and [the changes of 0.66.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.66.0) come with it.
- **Going back**: to 0.71.0, 0.70.0, 0.69.1, 0.69.0, 0.68.0, 0.67.0 or 0.66.0 nothing has to be done first. For 0.65.0 see the notes of 0.66.0.

**What a billing backup does not hold:** the usage history, your texts of the customer pages, the Bangla QR, the password and the network settings. They stay on the router while **Keep settings** is on. The archive from LuCI (step 1 below) and the copy in Google Drive hold them too.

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
