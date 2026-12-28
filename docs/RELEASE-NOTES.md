## নতুন কী (@VERSION@)

- **Telegram বট।** গ্রাহকের সব কাজ Telegram থেকেই: খোঁজা, পেমেন্ট নেওয়া, ঠিক করা বা বাতিল, Pay next month, প্ল্যান, স্পিড, ডিভাইস, গেস্ট কোড, নতুন গ্রাহক যোগ, মুছে ফেলা। প্রতিটা বদলের আগে একবার **Confirm**।
- **বট চালু করা:** Telegram-এ **@BotFather**-কে `/newbot` লিখে টোকেন নিন। প্যানেলের **System > Telegram bot**-এ টোকেনটা বসিয়ে **Connect** চাপুন, তারপর যে কোড দেখাবে সেটা বটকে পাঠান। এরপর বট শুধু আপনাকেই উত্তর দেবে। টোকেন কাউকে দেবেন না।
- **পরের মাসে বিল।** গ্রাহকের সাথে কথা বলে কার্ডের **Pay next month** চাপুন, আর কত তারিখ পর্যন্ত ইন্টারনেট থাকবে বেছে দিন। সেই তারিখ পর্যন্ত বিলের পাতা গ্রেসের মতোই আসবে, তারপর লাইন নিজে বন্ধ হবে।
- **গ্রাহকের পাতায় বাকি মাস।** কয় মাসের বিল বাকি, প্রতি মাসের তারিখ আর দাম, মোট টাকা আর বিল দেওয়ার শেষ তারিখ দেখায়। শুরু হওয়া প্রতিটা মাস পুরো ধরা হয়, দিনের বাড়তি হিসাব নেই।
- **কিছু টাকা দিলে** সবচেয়ে পুরোনো মাস আগে শোধ হয়। সব শোধ হলে লাইন বন্ধ থাকা দিনগুলো মেয়াদে যোগ হয়।
- Billing-এ নতুন তালিকা **Paying next month**: তারিখ বদলানো, এখনই বন্ধ করা, বা আগের গ্রেসে ফেরা।
- **অ্যাপ @APPVERSION@**: App settings-এর **Appearance**-এ Light, Dark বা ফোনের মতো।
- **0.59.0-তে ফেরার আগে** ওই তালিকার সবাইকে **Back to the usual grace days** দিন। না দিলে পুরোনো ভার্সনে তাদের লাইন বন্ধ হবে না। বট ব্যবহার করলে আগে **Disconnect bot** চাপুন।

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

**New in @VERSION@.** A Telegram bot for the owner: every control over a customer that the panel has, and adding customers. It answers one linked account, needs no open port and is off until a token is entered on the System page. Details: [TELEGRAM.md](https://github.com/devtanvirul/kahaf-os/blob/@COMMIT@/docs/TELEGRAM.md). "Pay next month": after a call the owner chooses the last day with internet for a customer who will pay later. The payment page keeps coming until then, and the line goes off after it. The customer page lists the unpaid months and the total. The app has light, dark and system colours. Before going back to 0.59.0, end these agreements, or the older version leaves those customers online. Details: [PAY-NEXT-MONTH.md](https://github.com/devtanvirul/kahaf-os/blob/@COMMIT@/docs/PAY-NEXT-MONTH.md).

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
