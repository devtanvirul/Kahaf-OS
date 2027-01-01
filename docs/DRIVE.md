# Copies of the whole router in Google Drive
Since 0.69.0, asked for by the owner on 2027-01-01: everything on the router goes to the owner's own Google Drive twice a day by itself, and after a reset one file brings all of it back. Off until the owner sets it up.

## Set up
LuCI, **Services**, **Kahaf OS**, **Backup of everything**, **Set up Google Drive**:

1. **Copy the script**.
2. Open script.google.com with your own Google account, **New project**. Delete what stands there, paste, save.
3. **Deploy**, **New deployment**, the gear, **Web app**. **Execute as**: Me. **Who has access**: Anyone. **Deploy**.
4. **Authorize access**, choose the account. Google warns that it has not checked this app, because the owner just made it: **Advanced**, **Go to the project**, **Allow**.
5. Copy the address under **Web app** into the LuCI page, choose a passphrase of at least 12 characters, **Save and send the first copy**.

The line then says when the last copy arrived. **Write the passphrase down and keep it away from the router.** Without it nobody can open a copy.

## When
At 03:10 and 15:10 in Dhaka. A copy that was missed, because the power or the line was off, goes as soon as both are back. After a failure the router tries again after 5 minutes, then less often, at least once an hour. **Back up now** sends one at once.

Drive keeps the newest 60 copies and one of each of the last 12 months, in the folder "Kahaf OS backups". The script moves older ones to the trash.

## Back after a reset
1. Install the same Kahaf OS or a newer one (docs/IMAGE.md), and open LuCI at the address of a fresh router, 192.168.1.1.
2. Download the newest `.kahafos` file from Drive.
3. LuCI, **Services**, **Kahaf OS**, **Restore from a backup file**. Choose the file, type the passphrase of that time.
4. The page shows the date, the number of customers and the version. **Restore and restart**. Leave the power on for about three minutes.

Everything is as it was: customers, payments, usage, customer pages, Bangla QR, Wi-Fi, networks, PPPoE, ZeroTier, certificates, Telegram bot, the password of the panel and that of the router. The copies go on with the same script.

Refused, with nothing changed: a wrong passphrase, a damaged file, a file of another router model, and a file of a newer Kahaf OS or OpenWrt than the installed one. What the router held before is kept in `/etc/kahaf-before`, and comes back by itself if the copy cannot be written completely.

**Two routers must never run with the same copy at the same time**: they would have the same addresses, ZeroTier identity and Telegram bot. A spare router of the same model (WR3000S V1) can take the copy when the first one is switched off.

## What is in a file, and what is not
- The files that an upgrade with "Keep settings" keeps, by the router's own list (`sysupgrade -l`), and which services start.
- All databases of `/etc/kahaf/state` as consistent copies, each checked. Programs go on working meanwhile.
- Not the older billing copies on the router (`backup-1` to `daily-2`) and not packages that the owner added from elsewhere.

## Security
- **The router seals the file before it leaves**: AES-256-GCM in parts, the key by scrypt from the passphrase, a new one for every file. The format is in drive/drive.h. Google and whoever gets into the Drive sees the size and the time, nothing else.
- **The router has no access to the Google account.** It knows the address of the script and a key that it made itself. With both one can add a file, and not read, list or delete one. Thirty files a day is the most.
- The script runs as the owner and Google asks for access to the whole Drive for it, because its simple Drive service knows no smaller permission. The script uses its own folder only, and its text is on the LuCI page to read.
- The passphrase is not stored. `/etc/kahaf-drive/config` holds the key that seals, for root only. Whoever is root on the router can read the live data anyway.
- The part that speaks to the internet runs as the user kahaf, without any capability, and can open the sealed file only. It speaks to script.google.com and script.googleusercontent.com and checks their certificates.
- A copy counts only when the script has read the file again from Drive and its SHA-256 is right.
- The file holds passwords of the Wi-Fi, of the provider, the keys of the certificates and all customers. The passphrase protects all of that, so it should be long and used nowhere else.

## When it does not arrive
The LuCI line says why: sign-in wanted ("Who has access" is not "Anyone"), no script at the address, another key, Google not reached, Drive full. The panel shows a box on the Overview when no copy has arrived for 36 hours, and **Backups** names the last one.

## How it works
`/usr/libexec/rpcd/kahaf-drive` (drive/) answers the LuCI page as rpcd object `kahaf-drive`. `/etc/init.d/kahaf-drive` keeps `kahaf-drive serve` running once it is set up. `kahaf-drive copy FILE` writes the same sealed file by hand. State for the panel: `/var/run/kahaf-drive/state`, operation 111, `/api/drive-state`.

## Tests
- `bash tests/drive.sh`: the program against the owner's script in an imitated Google. Every kind of failure, a copy while records change, refused files, the restore, and the way back after a broken restore.
- `node tests/luci_drive.cjs`, the LuCI lab (openwrt/lab/luci_setup.py), and the image in an emulator (openwrt/lab/image-check): a real copy and restore with the tools of OpenWrt.
- **Not tested: the real Google, and the real router.** The first copy after the setup shows at once whether Google takes it.

## Rollback
**Turn off** in the LuCI line, then install 0.68.0. Records and settings do not change. Files in Drive stay and can be opened by 0.69.0 or newer only.
