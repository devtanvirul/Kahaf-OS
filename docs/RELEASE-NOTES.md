## নতুন কী (@VERSION@)

- **Bangla QR দিয়ে বিল।** প্যানেলের নতুন **Bangla QR** পাতায় নিজের QR-এর ছবি দিন। গ্রেস আর মেয়াদ শেষের পাতায় গ্রাহক বিল, QR আর প্রাপকের নাম দেখবেন। বিকাশ, নগদ বা Bangla QR পড়ে এমন যেকোনো ব্যাংক অ্যাপে টাকা পাঠানো যায়।
- **"টাকা পাঠিয়েছি"।** গ্রাহক নাম, কত টাকা আর যে নম্বর থেকে পাঠিয়েছেন তার শেষ ৪ সংখ্যা লেখেন। প্যানেলের Overview-তে **Payments to check**-এ মিলিয়ে **Received, turn on** চাপলে তবেই ইন্টারনেট চালু হয়। অনুরোধ একা কিছুই চালু করে না। কম টাকা জমা হিসেবে থাকে।
- **মেয়াদ শেষেও খোলা।** চাইলে বিকাশ, নগদ আর WhatsApp-এর লেখা মেয়াদ শেষ গ্রাহকের জন্য কম গতিতে খোলা রাখা যায়। শুরুতে বন্ধ থাকে। আসল অ্যাপে এখনও পরীক্ষা হয়নি, কোনো অ্যাপ না খুললে মোবাইল ডেটা লাগবে বা তার ঠিকানা **Extra addresses**-এ যোগ করতে হবে।
- গ্রাহকের পাতায় আর "Kahaf OS" লেখা নেই, উপরের ছবিটা পুরো মাথা জুড়ে।
- **অ্যাপ @APPVERSION@**: কোনো গ্রাহক টাকা পাঠিয়েছেন বললে নোটিফিকেশন দেয়।
- হিসাবের রেকর্ড বদলায়নি, 0.58.0-তে ফেরা যায়। QR আর অপেক্ষায় থাকা অনুরোধ প্যানেলের Backups-এ থাকে না।

## ডাউনলোড

নিচে **Assets** থেকে `@FILE@` নামান। এই ফাইলের মেয়াদ শেষ হয় না। কেউ রিলিজটা মুছে না দিলে থাকবে।

**শুধু Cudy WR3000S V1 রাউটারের জন্য।** অন্য কোনো মডেলে, এমনকি Cudy-র অন্য মডেলেও দেবেন না, রাউটার নষ্ট হতে পারে। রাউটারে আগে থেকে OpenWrt 25.12 থাকতে হবে, আর LuCI-র **Status > Overview**-এ মডেল "Cudy WR3000S v1" দেখাতে হবে। পাশে "(OpenWrt U-Boot layout)" লেখা থাকলে দেবেন না। Cudy-র নিজের সফটওয়্যার থেকে সরাসরি দেওয়ার ফাইল এটা নয়।

**এই ফাইল শুধু এমুলেটরে (নকল রাউটারে) পরীক্ষা করা।** রিলিজ তৈরির সময় পর্যন্ত আসল রাউটারে বসানোর কোনো খবর নেই।

### বসানোর আগে ও বসানোর সময়
1. LuCI-র **System > Backup / Flash Firmware > Generate archive** আর প্যানেলের **Backups > Download**। দুটো ফাইল কম্পিউটারে রাখুন।
2. কম্পিউটার LAN পোর্টে তার দিয়ে লাগান। Cudy-র recovery ফাইল হাতের কাছে রাখুন।
3. একই LuCI পাতায় **Flash image…** চেপে ফাইলটা দিন। LuCI-র দেখানো SHA256 নিচেরটার সাথে মেলান।
4. **Keep settings** টিক রাখুন। **Force upgrade** কখনো নয়। তারপর **Continue**, ৫ মিনিট বিদ্যুৎ বন্ধ করবেন না।

পুরো নিয়ম আর ফেরার উপায়: [docs/IMAGE.md](https://github.com/devtanvirul/kahaf-os/blob/main/docs/IMAGE.md)

### ফোনের অ্যাপ
`@APP@` মালিকের জন্য Android অ্যাপ (Android 10 বা পরের)। এটা রাউটারে দেবেন না, ফোনে বসান। ভেতরে কোনো ঠিকানা বা পাসওয়ার্ড নেই, প্রথমবার নিজের রাউটারের ঠিকানা লিখে কোড মিলিয়ে নিতে হয়। নোটিফিকেশনের জন্য রাউটারে 0.58.0 বা পরের ভার্সন লাগে। নিয়ম: [mobile/README.md](https://github.com/devtanvirul/kahaf-os/blob/main/mobile/README.md)

## In English

**New in @VERSION@.** Customers pay by the owner's Bangla QR on the billing portal, then write their name, the amount and the last four digits of the sending number. The owner compares this with the SMS and confirms in the panel. Only that turns the internet on. bKash, Nagad and WhatsApp text can stay open after expiry (off by default, not yet tried with the real apps). The app notifies about such requests. Details: [PAYMENT-QR.md](https://github.com/devtanvirul/kahaf-os/blob/@COMMIT@/docs/PAYMENT-QR.md).

Kahaf OS @VERSION@ with OpenWrt 25.12.6 in one sysupgrade file. **Only for a Cudy WR3000S V1 that already runs OpenWrt 25.12 with the stock flash layout.** For no other model, not for the "OpenWrt U-Boot layout" (ubootmod), and not for a router with Cudy's own software.

Tested in an emulator only. There was no report of this file on a real router when the release was made. Flash memory, radios and bootloader cannot be tested there. No warranty. A fresh start has every Kahaf OS switch off, and the file holds no password, key or customer record.

`@APP@` is the Android app @APPVERSION@ for the owner of the router, for Android 10 or later: [how to use it](https://github.com/devtanvirul/kahaf-os/blob/main/mobile/README.md). It holds no address, code or password. The owner of this project uses it on one phone; other phones were not tried.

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
