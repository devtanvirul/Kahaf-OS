# The image for the Cudy WR3000S V1

One file with OpenWrt 25.12.6 and Kahaf OS together. The owner asked for it on 2026-12-23. It is built and checked by a machine. The owner wrote the one of 0.40.0 to the router on 2026-12-24 and it starts there. That of 0.55.0 followed on 2026-12-27, and the owner reported that everything is fine. For the others the emulator is the only evidence.

## What it changes, and what it does not

- The programs are the same as in the package. A router that has the package gains nothing for daily work.
- Kahaf OS is part of the system then. After a reset of the router it is still there, but empty: a reset deletes customers, payments, the owner account and all settings, as before. Only a downloaded backup brings the records back.
- OpenWrt itself stays 25.12.6. The kernel and the flash map are byte for byte those of the official file. Other parts, Wi-Fi control and the web server among them, carry the later repairs that OpenWrt publishes for this release. Its own image builder always takes them, and the build log lists every one.

## Which file

Only `kahaf-os-…-cudy_wr3000s-v1-sysupgrade.bin`, from [Releases](https://github.com/devtanvirul/kahaf-os/releases) or from the Actions page, "Image for the Cudy WR3000S V1". A download on the Actions page ends after three days, a release stays. When the owner asks for one, .github/workflows/release.yml makes it from a finished run and its SHA-256. It never replaces an existing release. The image must be newer than the last change in .github/workflows, or GitHub refuses the release. The Android app from [release/](../release/README.md) goes with it; that one is for the phone, not for the router. It is for a router that already runs OpenWrt and shows the model "Cudy WR3000S v1" in LuCI, Status, Overview. If "(OpenWrt U-Boot layout)" stands behind it, stop. Never use a file with "ubootmod" in its name.

## What was checked

openwrt/image.sh and openwrt/lab/image.sh, on every change:
- Model check, version, kernel, device tree and file layout equal the official file of the release, whose checksum is pinned. Drivers and start files too. Any other file may differ only when it comes from a signed package of OpenWrt that was repaired or built again, and the log names each one.
- No file of OpenWrt is missing. Every Kahaf file equals the checked package. All switches are off, ZeroTier is off, and there is no key, password or record inside.
- The file system starts in an emulated machine: LuCI and the setup page answer, all programs find their libraries, the owner account and the record program work. It then starts a second time with the settings saved by the first, as after an upgrade that keeps them: records, owner account and certificate are identical and the program runs by itself.

Not checked: the flash memory, the radios and the bootloader of the real router. No emulator has them.

## Before writing it

| Needed | Why |
| --- | --- |
| Stage D4 has passed | Memory and storage hold for a day. |
| System → Backup / Flash Firmware → Generate archive, kept on the computer | All settings of the router. |
| Panel → Backups → Download, kept on the computer with its passphrase | The customers and payments. |
| The router stays on power, best on a UPS | A power cut while it writes is the usual way to lose a router. |
| A computer on a LAN socket by cable, mobile data as a second internet | The Wi-Fi goes away meanwhile. |
| Cudy's own way back, prepared | See below. |
| A night without customers | About five minutes without internet, more if something fails. |

## Writing it from the panel

Since 0.66.0, without a sign-in to OpenWrt. The version that is installed must have this page already, so the first step to 0.66.0 still goes through LuCI as below. The switch "System page" of the LuCI page must be on.

1. Firmware update → Firmware file, choose the .bin of the release. The page checks the model, the name and, if it is pasted, the published SHA-256.
2. Type the panel password, "Send to the router and test". The router asks its own sysupgrade whether the file fits. A file that does not is deleted.
3. "Write now". The router saves a backup of the records, closes them and writes the file with all settings kept.
4. Leave the power on for five minutes. The page tells when the router answers again.

There is no way to force a file, to drop the settings or to write another file than the tested one (control/firmware.c). A release has no signature of its own: compare the SHA-256 with the release page. If the system does not write, all services start again and the page says so. Tested with a stand-in for sysupgrade only, never on a real router.

## Writing it from LuCI

1. System → Backup / Flash Firmware → Flash image…, choose the file.
2. LuCI shows a checksum. It must equal the line in SHA256SUMS. "Keep settings" stays ticked. If LuCI says that the image is not supported, stop. Never tick "Force upgrade".
3. Continue, and do not touch the router for five minutes.
4. The panel opens at its address with the same password. Customers and payments are there. System → Software shows kahaf-admin and zerotier.

Do not press anything in the panel while LuCI saves the settings and writes: it copies the records at that moment.

Packages that the owner added from elsewhere are not in the image and have to be installed again. Their settings stay.

Afterwards do not use System → Attended Sysupgrade. It asks a server of OpenWrt for the next image, and that server does not know Kahaf OS.

## Way back

- The router starts, but something is wrong: write the official 25.12.6 sysupgrade file of the same model the same way, then install the package again.
- It does not start: [Cudy's recovery](https://www.cudy.com/blogs/faq/how-to-recovery-the-cudy-router-from-openwrt-firmware-to-cudy-official-firmware). Official software of the model renamed to `recovery.bin`, a computer with the fixed address 192.168.1.88 on a LAN socket with the program tftpd64, and the reset button held while the power comes on until the file is sent. It removes OpenWrt and all settings. The page does not name the models, and it works only with Cudy's own bootloader. It is not tested on this router.
