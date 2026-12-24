# Package lifecycle lab · 08a.5

Use the clean-install job in .github/workflows/sdk.yml on a disposable runner.
No router, real password, customer record, production certificate or personal
computer is involved. Never upload the lab ramdisk, build tree or private state.

## Why two SDKs

The pinned OpenWrt 25.12.6 ARM SystemReady root filesystem advertises
aarch64_generic. The Cudy target uses aarch64_cortex-a53. The Filogic job
continues to build the target APK and run the existing staged tests. The new
job uses the matching armsr/armv8 SDK for real apk transactions. Neither job
overrides architecture checks. A successful generic install cannot establish
the physical board layout, kernel ABI, free flash, overlay behavior or recovery.

## Reproduction

The workflow checks out the current PR and places PR #14's merge commit
d54f119368755e41c16179536a7ecc4bbd2691b5 in previous/. With the workflow
prerequisites, run bash openwrt/sdk.sh install. The SDK builds both versions
from their own source. The job indexes local dependency APKs together with
both admin APKs. The temporary signing key stays outside the guest. Only a
test public key and a signed repository index enter the lab. Individual APKs
are unsigned. No permanent keyring or package feed change is needed.

Two independent QEMU boots start with a clean pinned rootfs, 256 MiB guest
RAM, no external route and no disk. A test PID 1 launches ubusd and procd.
This exercises package scripts and their account creation outside a normal
boot. Synthetic inputs are held in the temporary lab only. No preinstalled
admin files, verifier, database or credentials directory should exist.

1. Reject the feed without its test key. Resolve dependencies by package name
   using the isolated signed repository. Confirm both UCI gates are off.
2. Test a fresh 0.48.0-r1 install and a separate 0.5.0-r1 to 0.48.0-r1 upgrade.
   Bootstrap a private empty database via the existing password pipe. Reject
   short and repeated setup. Preserve the verifier, database and custom
   management setting across the disabled upgrade.
3. Create and rotate a guest TLS identity. Verify the public leaf via the
   isolated serial channel. Only then enable the management listener in the VM.
   Run [browser setup or password recovery](ENROLLMENT.md). Verify customer denial, login, the empty
   registry and logout. No password or private key should appear in logs.
   On the fresh boot, switch the billing gate on, run the writer steps, kill the
   writer, check retained records and switch back to the read-only panel.
   With all six services on, install the same package with another release and
   build id, then the first one again. No command line changes. Every program
   must be a new process from an existing file (KAHAF_REPLACE_PASS).
4. Clear both enable flags and let package removal stop the live processes. Verify program,
   init, listener and socket removal while retaining private data and TLS identity.
   Retention is deliberate. Removing a package is not a secure erase.

Require KAHAF_INSTALL_PASS fresh and KAHAF_INSTALL_PASS upgrade, along with
KAHAF_UPGRADE_PASS and both browser passes. Preserve the independent Filogic
and host regression checks. Discard both guests and all test keys to roll back.
Reverting to PR #14 removes browser enrollment and retains the offline lab.
No production downgrade or automatic recovery is attempted.

## OpenWrt upgrades

An upgrade replaces the system and removes every added package. With "Keep
settings" OpenWrt keeps /etc/config/kahaf and, from 0.28.0, all of /etc/kahaf:
records, backups, owner account and certificate. Before an upgrade download an
encrypted backup from the panel. Afterwards install the same or a newer
package. Its services then start with the kept records. Until then no customer
rule is active, because the programs that enforce them are gone.

A backup file made by LuCI contains the same private files.

## Offline identity contract

The native admin binary accepts tls-init or tls-rotate with the private parent
directory and a numeric RFC1918 or ULA management IP. These are offline
operations for a trusted provisioner running under the dedicated account.
Stop management before rotation. The init scripts never create credentials
or enable networking on their own. Credentials and TLS files stay outside
the web root. The helper uses OpenSSL libcrypto already required by the worker.

A new P-256 key and self-signed server certificate for 820 days with IP SAN are
created under a private staging directory. The initial publish refuses
replacement. Rotation exchanges the whole directory, requires the managed
marker, checks file ownership and permissions and refuses extra entries.
Back up private state securely before rotation. A sync failure after exchange
can leave a new active pair and a hidden old directory. Inspect privately
before retrying. Filesystem durability and interrupted writes require a
separate power-loss test.

Self-signing does not establish browser trust. The test runner uses its
isolated serial channel to obtain the public certificate and pin the browser.
Owner-facing secure enrollment and renewal, trusted time, certificate expiry
handling, real storage limits, upgrade while enabled, reinstall policy and
device recovery are separate work. Never bypass certificate warnings on a
live device. Task 04 remains open.
