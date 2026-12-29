## What is new in @VERSION@

- **A new design** for the whole panel, the sign-in page and every page that a customer sees. Two friends use the Wi-Fi beside a river, and the picture follows the time in Dhaka: morning from 06:00, afternoon from 16:00, night from 19:00. Light and Dark stay your choice.
- **The live speed is the river.** On the Overview the water stands as high as the measured download, and a boat sails at the newest reading.
- **Customers in clear lines.** Each line shows the state, the days left, the speed now, **Pay** and **Open**. Open brings a sheet with devices, plan, history and every other action.
- **The bill is a ticket.** Customers see what is due, their QR and how much of the month is left, on phones from 320 pixels on.
- **Lighter pages.** The packed pages of the panel take 139 KB, 13 KB less than in 0.61.0.
- **Everything else is as in 0.61.0:** every feature, billing rule, record and setting. Details: [RIVER.md](https://github.com/devtanvirul/kahaf-os/blob/@COMMIT@/docs/RIVER.md).
- **App @APPVERSION@** has the same colours and the boat as its icon. Install it over the app you have, your settings stay. The older app also works with this version.
- **Going back to 0.61.0** needs nothing. Before an older version: press **Disconnect bot** if you use the Telegram bot, and before 0.59.0 or older also give everybody on "Paying next month" **Back to the usual grace days**.

## Download

Take `@FILE@` from **Assets** below.

**Only for a Cudy WR3000S V1 that already runs OpenWrt 25.12 with the stock flash layout.** LuCI, **Status > Overview** must show the model "Cudy WR3000S v1". Not for any other model, not even another one by Cudy: it can break the router. Not for "(OpenWrt U-Boot layout)", and not for a router with Cudy's own software.

**Tested in an emulator only.** There was no report of this file on a real router when the release was made. Flash memory, radios and bootloader cannot be tested there. No warranty. A fresh start has every Kahaf OS switch off, and the file holds no password, key or customer record.

### Install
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
