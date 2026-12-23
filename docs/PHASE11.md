# Phase 11 verification record

The admin panel is English. The customer portal is Bengali. User-entered content and frozen v7.3 remain unchanged. Phase 11 stays open until the target gates in TASKS.md are satisfied.

## Evidence from disposable environments

| Area | Verified result | GitHub Actions |
| --- | --- | --- |
| Backup and recovery | Earlier private ledger, paired and scoped recovery through #85. The durability suite still requires all paired, scoped and mode restart markers. | [Guest regression](https://github.com/devtanvirul/Kahaf-OS/actions/runs/51070383276) |
| Real lease expiry | Three DHCP acquisitions. The second lease expired while dnsmasq remained alive. A fresh IPv6 reply alone could not release the hold. | [#102](https://github.com/devtanvirul/Kahaf-OS/actions/runs/51067374112) |
| English mode controls | Chromium at 360px, cookie and CSRF rejection, explicit confirmation, stale revision, rollback, restart and sign-out. | [#103](https://github.com/devtanvirul/Kahaf-OS/actions/runs/51068413021) |
| Supervision | ARM64 OpenWrt procd, separate credentials and TLS origins, three leases, ten IPv6 challenges, authenticated revisions 2 to 4 and billing continuity. Forwarding remained off. | [#105](https://github.com/devtanvirul/Kahaf-OS/actions/runs/51070383276) |
| Packet handling | A separate Linux namespace exercised the HTTPS worker with actual nftables, HTB, dual-stack forwarding, portal denial and restoration, independent paths and measured rates. | [#106](https://github.com/devtanvirul/Kahaf-OS/actions/runs/51070630323) |
| Updates and reset boundaries | Pinned stock reference comparison, isolated APK install and upgrade, temporary data mount removal, new TLS identity, enrollment and disabled remote defaults. | [#104](https://github.com/devtanvirul/Kahaf-OS/actions/runs/51072132651) |

A newer package over a running panel, uploaded as LuCI does it, is tested in the clean-install guest from 0.5.0 (KAHAF_UPLOAD_UPGRADE_PASS). On the router this is untested.

Reproduce with the hosted jobs described in docs/TESTING.md, policy/MODES.md, openwrt/INSTALL.md and firmware/README.md. The HTTPS test listener and the privileged namespace harness are separate disposable components. Neither is included as an enabled production controller. The stock file comparison gives no permission to install it.

## Results on the owner's router

Reported by the owner through screenshots and words, separate from the CI evidence. The owner did every step in the browser. OpenWrt 25.12.6. Rows without a version are for package 0.32.1, signed build [51242681307](https://github.com/devtanvirul/Kahaf-OS/actions/runs/51242681307). Package 0.34.0 is signed build [51271065847](https://github.com/devtanvirul/Kahaf-OS/actions/runs/51271065847).

| Date | Stage of [BENCH.md](BENCH.md) | Result |
| --- | --- | --- |
| 2026-12-23 | A1, public key through a LuCI restore | The router restarted. The owner reports that everything works as before. |
| 2026-12-23 | A2, package lists and upload in LuCI | 11,159 packages listed. libopenssl3 3.5.10-r1, libpthread 1.2.5-r5, libsqlite3-0 3.53.1-r1 and kahaf-admin 0.32.1-r1 installed without an error. |
| 2026-12-23 | A2, setup page | Services → Kahaf OS opens in the real LuCI and says "Not running". Every switch is off, no network is chosen. The owner reports that internet, Wi-Fi and LAN4 work as before. |
| 2026-12-23 | B, customer network | Created from LuCI as a new Wi-Fi without a socket. The owner reports: a phone on it has internet, the router's admin page does not open there, the wired network works as before. |
| 2026-12-23 | C1, panel and billing | Certificate created, owner password set through the one-time window, admin panel and billing switched on. The owner signed in to the panel on the own network. |
| 2026-12-23 | C2, payment | An invented customer with a fee of ৳500 started with a plan paid through 22/01/2027. A payment of ৳1000 added two months, to 22/03/2027 with ৳0 credit. The reversal brought back 22/01/2027. Backup, delete, import and restore are still open. |
| 2026-12-23 | A1 and A2 again, 0.34.0 | LuCI refused the file twice with "UNTRUSTED signature", because the router did not have the key of this build. Every build has its own key, and a router reset removes it. After the owner reset the router, restored a router backup and then this build's key, the file installed without an error. |
| 2026-12-23 | Setup page after that, 0.34.0 | Networks, certificate, "Owner password: Set" and the two switches for panel and billing were back from the router backup. The panel did not start, also not after a restart. The system log shows a crash loop for kahaf and kahaf-https. See RESTORE-OWNER in BUGS.md. |
| 2026-12-23 | Setup page, later the same day | "Running at https://192.168.1.1:8443/", with networks, certificate and password as before. The installed version is not confirmed. The link opened "HTTP ERROR 400" in Chrome, see LUCI-LINK in BUGS.md. With the address typed in a new tab the owner signed in. The records are not looked at yet. |
| 2026-12-23 | C2, customers and backup | The owner reports: adding a customer, payment, reversal, deletion and the way back from the panel's backup worked. No dates, no name of the copy used and no installed version were given, so this is a report and not a measurement. The owner did not find the backup at first, see BACKUP-HIDDEN in BUGS.md. The import of the file made with 0.32.1 is not reported. |
| 2026-12-23 | A1 and A2 again, 0.36.1 | Signed build [51343217743](https://github.com/devtanvirul/Kahaf-OS/actions/runs/51343217743). The owner restored its key, the router restarted and everything ran as before. The package was uploaded over the installed one, then the router was restarted once. The panel opens, customers and bills are there and Billing shows "Collect bill". |
| 2026-12-23 | D1, before | "Flow offloading type" is None. The System page of the panel said that service control is not available: "System page" was still off in LuCI, and the text did not say where to switch it on. See CONTROL-TEXT in BUGS.md. |
| 2026-12-23 | D1, 0.36.1 | "System page" and Usage switched on in LuCI, customer Wi-Fi switched on, one test phone approved from the Devices page. After about 0.28 GB of planned downloads "Top customers today" showed 0.25 GB while the last minutes were probably not saved yet. A later reading is still open. |
| 2026-12-23 | D2, 0.36.1 | Customer page and access by plan switched on. The owner reports for one test phone: after "Block customer" the internet stopped and the notice page opened, after unblocking the internet came back by itself. An expired plan also led to the page, with the amount due and the owner's own payment text. The button for calling support opens the phone number. No times were measured, and a second kind of phone was not tried. |
| 2026-12-23 | D3, 0.36.1 | The owner set speed limits for the test phone and reports that they work. No numbers were given. |
| 2026-12-23 | D4, start | 125.33 of 233.95 MiB memory available, 3.79 of 44.24 MiB disk used. After about half an hour of use on two phones 125.16 and 3.91 MiB, without a complaint about speed. |
| 2026-12-23 | A1 and A2 again, 0.38.0 | Signed build [51368972058](https://github.com/devtanvirul/Kahaf-OS/actions/runs/51368972058) installed. A reload keeps the sign-in. The package zerotier was installed from LuCI and the network number saved. Line 5 of the LuCI page showed "[object HTMLButtonElement]" instead of its buttons, see REMOTE-BUTTONS in BUGS.md. |
| 2026-12-23 | D4, after 0.38.0 and a restart | 124.82 MiB memory available, 5.44 MiB disk used. |
| 2026-12-23 | Panel from outside, 0.38.1 | The router joined the owner's ZeroTier network and line 5 says "Running at". On mobile data the sign-in page opened on the phone, but "Sign in" did nothing. See SLOW-LINK in BUGS.md. The repair in 0.38.2 is not on the router yet. |

The end of D4 is still open.

## Evidence required before release

The order of the first device tests is in [BENCH.md](BENCH.md). Use the [Task 04 evidence intake worksheet](TARGET-EVIDENCE.md) to record an independently reviewed, redacted target and recovery summary before requesting bench work.

1. Confirm board ID and revision, bootloader layout, partition map, kernel ABI, available storage and independent management access. Unknown or inconsistent evidence blocks image selection.
2. Verify a private backup, known-good recovery image and recovery method. Identify a spare target or approved downtime and obtain explicit permission for the exact action. Never include credentials, customer databases or private keys in the repository.
3. On approved equipment only, verify the supervised production installer against the real interface map. Check hardware offload, dual-stack withdrawal, per-account caps, Bengali portal and management continuity through interruption and reboot.
4. Confirm private restore, power-loss recovery, keep-settings upgrade and clean reset. Verify installed Kahaf software survives integrated reset and customer records, credentials and TLS identity do not reappear. Record measured memory and overlay use.
5. Check that remote management stays disabled after boot, upgrade and reset. Any optional remote connection requires its own authorization and isolation test. Keep LAN4 and personal traffic untouched.

Record the target evidence separately from CI. Stop on a failed gate. Do not build a model-specific image or advance to release solely on these guest results.
