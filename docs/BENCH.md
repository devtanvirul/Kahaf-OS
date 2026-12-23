# First hardware test on a spare router

A plan, not a permission. Nothing here may be done on the router that is in use. Every step on a device needs the owner's approval for that step, see [Task 04](TARGET-EVIDENCE.md). No image is built or flashed in this plan. It installs one removable package on a stock OpenWrt.

All owner steps use a browser. Never write down or send passwords, keys, serial numbers, MAC addresses, backup files or customer records. Use invented customers only.

## Needed

- A second Cudy WR3000S whose printed label says V1, not connected to customers.
- An internet cable for it from a network where an interruption does not matter. Not LAN4 of the router in use.
- A computer for its own network, two phones as customers: one Android, one iPhone.
- The recovery method for exactly this model, read and prepared before the first step. The page of Cudy names a computer at 192.168.1.88 on a LAN socket, the file `recovery.bin` and the reset button held while the power comes on. It does not list the WR3000S by name, so confirm that with Cudy first.

## Open before the start

| Question | Why it blocks |
| --- | --- |
| Does the label match the model that LuCI shows, and which partition layout does the device have? | A recovery file for another layout can make the router unusable. |
| Which bootloader does it have, the one from Cudy or a changed one (OpenWrt calls that layout ubootmod)? | Cudy publishes a [recovery over TFTP](https://www.cudy.com/en-th/blogs/faq/how-to-recovery-the-cudy-router-from-openwrt-firmware-to-cudy-official-firmware?page=7) with their own firmware. A forum user quotes Cudy support that this [cannot bring back a changed bootloader](https://forum.openwrt.org/t/cudy-wr3000p-unusable-after-25-12-2-update-what-went-wrong/249774). Keep the original one, and never use a file with ubootmod in its name on it. |
| How does the package reach the browser? | CI builds the package and deletes it. Offering it as a download is a publication and needs the owner's approval. |
| Does LuCI's software page accept this package, and are its dependencies available there? | OpenWrt 25.12 [signs only the package list](https://forum.openwrt.org/t/apk-untrusted-signature-errors-with-packages-compiled-with-sdk/249479), not single files. Installation is tested so far only with a private test repository in a guest. |

## Steps

Stop at the first result that differs. Note what the page said and do not try to repair it.

| # | Do | Expect |
| --- | --- | --- |
| 1 | Status → Overview in LuCI. Compare model, target and release with the label and with the build. | WR3000S v1, mediatek/filogic, the release the package was built for. |
| 2 | Install the package. Restart once. | Internet, Wi-Fi and LuCI work as before. Services → Kahaf OS says "Not running". Every switch is off. |
| 3 | Create customer network, one socket that no computer uses. | The page answers within 90 seconds. A phone or computer on that socket gets an address and internet, but reaches neither LuCI nor the panel. |
| 4 | Choose both networks, Save & Apply, create the certificate, set the owner password, switch on Admin panel and Billing. | The fingerprint in the browser equals the one in LuCI. The panel opens on the own network only. |
| 5 | Add two invented customers with one phone each, take a payment, reverse it. | Balance and dates as in the review. |
| 6 | Switch on Usage. Download a file of known size, 1 GB for example. | After about ten minutes the usage is close to the file size. Note the difference in percent. |
| 7 | Switch on the customer page and Access by plan. Block one customer. | That phone loses internet within about ten seconds. The other phone and the own network do not notice. |
| 8 | Reconnect the blocked phone. Repeat with the other kind of phone. | The Bengali page opens by itself, or at the address of the page. Note which. |
| 9 | Unblock. Set 10 Mbit/s down and 5 up. Run a speed test. | Close to the limit. Repeat with hardware flow offloading on: the panel must say that access is not reliably enforced. |
| 10 | Change customer Wi-Fi in the panel, then do not confirm. | The earlier Wi-Fi is back after two minutes. |
| 11 | Pull the power during a payment review, and once directly after a confirmation. | The router starts. A confirmed payment is there once, an unconfirmed one is not. |
| 12 | Note free memory and storage with everything on, after an hour. | At least 60 MB memory and 5 MB storage free. These two limits are our own choice. |
| 13 | Download an encrypted backup, delete a customer, import and restore the file. | All records are back. |
| 14 | Upgrade OpenWrt with "Keep settings", install the package again. | Records, password and certificate are kept. |
| 15 | Switch everything off and remove the package. | Stock behaviour. The records stay in /etc/kahaf until they are removed. |

## Afterwards

Write the results into docs/PHASE11.md, separate from the CI evidence, with date and package version. The image of Phase 12 needs all steps passed and its own approval. A pass on the spare does not permit a change on the router in use.
