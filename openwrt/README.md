# Cudy WR3000S v1 · native package lab

Scope: native admin worker and [opt-in procd service](SERVICE.md) for OpenWrt 25.12.6, mediatek/filogic. Requires a private pre-provisioned state and dedicated account. The [HTTPS listener](HTTPS.md) is separately opt-in. No customer records, firmware or Python dependency in the APK.

The [0.5.0 package lifecycle lab](INSTALL.md) uses a separate SDK matching
the generic guest. The target build remains pinned to Filogic.

## Release evidence

The supplied LuCI screen reports Cudy WR3000S v1, ARMv8, mediatek/filogic, OpenWrt 25.12.6 r33311-981c978eff and kernel 6.12.112. Compare with the [official target directory](https://downloads.openwrt.org/releases/25.12.6/targets/mediatek/filogic/), [version](https://downloads.openwrt.org/releases/25.12.6/targets/mediatek/filogic/version.buildinfo), [profiles](https://downloads.openwrt.org/releases/25.12.6/targets/mediatek/filogic/profiles.json) and [kernel packages](https://downloads.openwrt.org/releases/25.12.6/targets/mediatek/filogic/kmods/). The directory lists standard and ubootmod images separately. A model name or screenshot does not distinguish the two. Never use this worker check to select a firmware image.

Expected userspace is aarch64_cortex-a53, GCC 14.3.0, musl. The worker uses SQLite and libcrypto from the OpenWrt sqlite3 and openssl packages. It has no kernel module. The kernel version displayed by LuCI does not independently establish the running kernel ABI hash.

## Validation

On a disposable x86_64 Linux build host, follow .github/workflows/sdk.yml from the repo root. Run bash openwrt/sdk.sh as an unprivileged user. No access to a router or customer data is required. The job pins the release files and SDK archive by SHA-256, checks the profile and architecture and uses the release feed revision. It builds in temporary space. Nothing is flashed, installed on a router or published to releases. All tests use disposable synthetic data. Inspect the Actions job for the package hash, bytes, dynamic dependencies and QEMU result. Compressed package size excludes external libraries and persistent state.

## Before any installation

Keep task 04 open. Confirm the actual board name, installed package architecture, package database and dependencies, overlay filesystem, available flash, RTC/time source and recovery path on an isolated device. Check the selected SDK and release again if the router has changed. Verify working backup and restore independently. Do not send credentials or upload raw backups. Test install, removal, power interruption, first setup and offline recovery on spare equipment with an independent management path. Keep the current LAN4 downstream connection and WAN unchanged. No setting or firewall change is needed for CI.

Rollback for this checkpoint is to revert the package recipe, CI files and portability change on the feature branch. There is no live device state to restore.
