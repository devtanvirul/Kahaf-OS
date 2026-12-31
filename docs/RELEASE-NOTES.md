## What is new in @VERSION@

- **Update the firmware from the panel.** Page **Firmware update**: choose the .bin, give your panel password, and the router tests the file, saves your records and writes it. **From the next version on.** To get to @VERSION@ itself, LuCI is needed one last time. The page needs the **System page** switched on.
- **Bills without an extra charge.** **Billing > Billing settings > Use the recommended settings**: no extra charge for overdue days, bills to day 30, grace to day 5 of the next month. **Nothing changes until you press Save.** Every customer can have other settings.
- **Billing summary** for each month, a collection list with filters and groups, part payments, corrected and printed receipts, a report by day, month and customer.
- **Tabs for each customer** with payments, devices, usage, activity and your own notes. Several customers can be changed at once, with a preview.
- **Requests with a transaction ID.** Customers who say that they paid can write it down, and one that was used before is marked.
- **Devices** can have a name of your own and move to another customer. Conflicts with other routers are remembered.
- **Overview** shows this month, today's tasks and what happened last. **A backup every day** by itself.
- **No record changes with the update**, tested with made-up customers from 0.54.0 to @VERSION@ and back.
- **App @APPVERSION@** is the same as in 0.65.0. There is nothing to install if you have it.
- **Going back to 0.65.0**: turn the extra charge back **On** first. Your notes, groups and corrected receipts stay in the records, 0.65.0 does not show them. Before an older version the notes of 0.65.0 hold too.

## Download

Take `@FILE@` from **Assets** below.

**Only for a Cudy WR3000S V1 that already runs OpenWrt 25.12 with the stock flash layout.** LuCI, **Status > Overview** must show the model "Cudy WR3000S v1". Not for any other model, not even another one by Cudy: it can break the router. Not for "(OpenWrt U-Boot layout)", and not for a router with Cudy's own software.

**Tested in an emulator only.** There was no report of this file on a real router when the release was made. Flash memory, radios and bootloader cannot be tested there. No warranty. A fresh start has every Kahaf OS switch off, and the file holds no password, key or customer record.

### Install
From @VERSION@ on, the page **Firmware update** in the panel does this. From an older version:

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
