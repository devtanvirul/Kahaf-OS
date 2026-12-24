# First hardware test on the router in use

The owner has one router and decided on 2026-12-23 that the test runs on it. This is a plan, not a permission: each stage needs the owner's approval for that stage, given after the stage before it was reported. A spare router would be safer, because a fault here also stops the internet of everybody behind it.

No firmware is flashed and no image is built. The test adds one removable package to the OpenWrt that is already there. All owner steps use a browser. Never write down or send passwords, keys, serial numbers, MAC addresses, backup files or customer records.

## Rules for every stage

- At night, with the owner next to the router and on a cable, and with mobile data as a second internet.
- LAN4, the internet connection, the downstream router and the owner's own network are not changed. The customer network of this test is a new Wi-Fi without any socket.
- Only invented customers and one or two of the owner's own phones on the new Wi-Fi. No real customer moves before stage E.
- Stop at the first result that differs. Note what the page said, go back as described, and do not try to repair it.

## Before stage A

| Needed | Why |
| --- | --- |
| A fresh backup from System → Backup / Flash Firmware → Generate archive, kept privately by the owner | It holds the settings of the working router. The owner only confirms that it exists. |
| At least 15 MB free under "Disk space" on the overview page | The package and its two libraries need about 5 MB by estimate. Records and backups grow. |
| Model on the printed label: WR3000S, V1 | Agrees with LuCI, or everything stops. |
| The recovery method of Cudy, read beforehand | Not needed for a package. It is the last way back if the router does not start for another reason. The page of Cudy names a computer at 192.168.1.88 on a LAN socket, the file `recovery.bin` and the reset button held while the power comes on. It does not list the WR3000S by name. It [cannot bring back a changed bootloader](https://forum.openwrt.org/t/cudy-wr3000p-unusable-after-25-12-2-update-what-went-wrong/249774), so nothing here touches the bootloader and no file with ubootmod in its name is used. |
| A signed package | The owner starts it on the Actions page: "Signed package for the hardware test", Run workflow, tick the box. The download disappears after three days. |

## Installing from LuCI

Tested in the guest with the software page helper of the real OpenWrt 25.12.6 image:

- An unsigned package file is refused. LuCI does not pass on the option that would accept it, and that check must not be weakened.
- A signed file installs once the router has the public key. The key can arrive through System → Backup / Flash Firmware → Restore, as an archive that holds only this key file. No other setting changed. LuCI restarts the router after a restore.
- Use a new key pair for every offered build and destroy the private half in the same CI job. Then the key on the router can never approve another file. Nobody has to keep a secret.
- In the guest the dependencies come from the test repository, on the router from OpenWrt's own list. Press "Update lists" before the upload.

[openwrt/offer.sh](../openwrt/offer.sh) signs the package and writes the key archive. The guest installs exactly these files. The owner installed the first build on 2026-12-23. The dependencies came from OpenWrt's own list without a problem, see [the results](PHASE11.md#results-on-the-owners-router).

## Stages

| Stage | Do | Expect | Effect on others | Way back |
| --- | --- | --- | --- | --- |
| A1 | Restore the archive with the public key of this very build. After a router reset, or after restoring an older router backup, do it again. | The router restarts. Everything works as before. | No internet for about two minutes. | The key alone does nothing. |
| A2 | System → Software: Update lists, upload the signed package. | Services → Kahaf OS says "Not running". Every switch is off. Internet, Wi-Fi and LAN4 as before. | None expected. | Remove kahaf-admin on the same page. |
| A3 | Watch for one day. | Free memory and storage hardly change. | None expected. | As A2. |
| B | Services → Kahaf OS → Create customer network: a new Wi-Fi name and password, no socket. The panel does not start without such a network. | The page answers within 90 seconds. A phone on the new Wi-Fi has internet, but does not reach LuCI. From the own network the page of a router there opens at its 10.66.0.x address. LAN4 as before. | All Wi-Fi can drop for some seconds. | LuCI goes back by itself if the page cannot be reached. Later: remove the parts named kahaf_customer in LuCI. |
| C1 | Choose both networks, Save & Apply, create the certificate, set the owner password, switch on Admin panel and Billing. | The fingerprint in the browser equals the one in LuCI. The panel opens on the own network, not on the new Wi-Fi. | None expected. | Switch both off. |
| C2 | Add two invented customers, take a payment, reverse it. Download an encrypted backup, delete a customer, import and restore the file. | Balance and dates as in the review. All records are back. | None expected. | Delete the invented customers. |
| D1 | First look at Network → Firewall → "Flow offloading type" in LuCI, without changing it. If it is not "None", stop: usage would record nothing. Then tick "System page" in LuCI under Services → Kahaf OS, Save & Apply, and switch on "Data usage collection" on the System page of the panel. Download a file of known size on the test phone. | After about ten minutes the usage is close to the file size. | None expected. | Switch it off. |
| D2 | Register the test phone first: every device that is not registered loses internet on the customer Wi-Fi. Switch on the customer page and Access by plan. Block one test phone, then unblock it. Repeat with the other kind of phone. | It loses internet within about ten seconds. Own network and LAN4 do not notice. The Bengali page opens by itself, or at its address. A phone that was already connected may need its Wi-Fi off and on once. | None expected, the rules apply to the new network only. | Switch it off, or choose plain OpenWrt mode. |
| D3 | Set 10 Mbit/s down and 5 up. Run a speed test. | Close to the limit. With hardware flow offloading on, the panel must say that access is not reliably enforced. Do not change that setting for the test. | None expected. | Remove the limit. |
| D4 | One day with everything on. Note free memory and storage. | At least 60 MB memory and 5 MB storage free. These two limits are our own choice. | None expected. | Switch everything off. |
| E | Move real customers, one by one. | Needs its own plan after A to D were reported. | Yes. | Part of that plan. |

Not done on the router in use: pulling the power, an OpenWrt upgrade, changing the internet connection, moving sockets. These stay open and are marked as untested.

## Afterwards

Write the results into docs/PHASE11.md, separate from the CI evidence, with date and package version. The image of Phase 12 needs the open tests, Task 04 and its own approval.
