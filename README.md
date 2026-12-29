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

## Start in the browser

1. Take a copy of the branch with **Code → Download ZIP** on GitHub. Unpack it, open `emulator/Kahaf-OS-v7.3.html` in a browser and press **Try demo**.
2. Look at the result of the latest commit under **Actions → Kahaf checks**. A green mark is about the software tests only, not about a real router.
3. In Codex or Claude Code choose the same branch and start from [START-HERE.md](START-HERE.md). Before changing to another AI, see that the work is pushed to GitHub. Never let two work on one branch at the same time.
4. Put no file from here on a real router without a test plan and the owner's yes. Keep personal files, real customer data and passwords out of this public repository.

See [status](STATUS.md), [plan for the first device test](docs/BENCH.md), [roadmap](TASKS.md), [requirements](docs/REQUIREMENTS.md), [device gates](firmware/README.md), [test plan](docs/TESTING.md) and [source guide](emulator/v7.3/README.md).
