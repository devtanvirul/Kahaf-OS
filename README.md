# Kahaf OS

**New here, or giving this to another AI? Read [START-HERE.md](START-HERE.md).** The file for the router is under [Releases](https://github.com/devtanvirul/kahaf-os/releases), only for the Cudy WR3000S V1.

Customer management for OpenWrt routers by [Tanvirul Islam](https://devtanvirul.com/). It is an ordinary OpenWrt package, `kahaf-admin`. After installation everything is off until the owner switches it on.

What the package contains today:

- an English admin panel on the owner's own network: customers, devices, payments, usage, network and system pages
- a Bengali page for customers with their status, which opens by itself when access has ended
- access by plan and expiry, speed limits, fair sharing of the line
- a LuCI page under Services → Kahaf OS for the first setup, the customer network, the certificate and a forgotten password
- rotating backups, encrypted download, and records that survive an OpenWrt upgrade

**Tested mainly in namespaces and virtual machines.** Some functions were also tried on one real router, by [the owner's reports](docs/PHASE11.md#results-on-the-owners-router). See the [delivery matrix](docs/REQUIREMENTS.md#delivery-matrix) for every feature and its limits, and [the evidence needed first](docs/TARGET-EVIDENCE.md).

## ব্রাউজার থেকে শুরু

১. GitHub-এর **Code → Download ZIP** দিয়ে এই ব্রাঞ্চের কপি নিন। ZIP খুলে `emulator/Kahaf-OS-v7.3.html` ব্রাউজারে খুলুন। **Try demo** চাপুন।
২. **Actions → Kahaf checks**-এ সর্বশেষ commit-এর ফল দেখুন। সবুজ চিহ্ন শুধু সফটওয়্যার পরীক্ষার ফল, আসল রাউটারের নয়।
৩. Codex বা Claude Code-এ একই ব্রাঞ্চ বেছে [START-HERE.md](START-HERE.md) থেকে নির্দেশনা দিন। অন্য AI-এ যাওয়ার আগে কাজ GitHub-এ push হয়েছে কি না দেখুন। একই ব্রাঞ্চে দুজনকে একসঙ্গে কাজ করতে দেবেন না।
৪. বাস্তব রাউটারে পরীক্ষার পরিকল্পনা ও আপনার অনুমতি ছাড়া এই ফাইলগুলো রাউটারে আপলোড করবেন না। ব্যক্তিগত ফাইল, আসল গ্রাহকের তথ্য বা পাসওয়ার্ড এই পাবলিক রিপোতে রাখবেন না।

See [status](STATUS.md), [plan for the first device test](docs/BENCH.md), [roadmap](TASKS.md), [requirements](docs/REQUIREMENTS.md), [device gates](firmware/README.md), [test plan](docs/TESTING.md) and [source guide](emulator/v7.3/README.md).
