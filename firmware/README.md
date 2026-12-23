# Build and recovery gates
Keep the running upstream DHCP path and LAN4 personal/recovery path unchanged. Do not reconfigure the downstream router. Confirm its AP/router mode, uplink port and whether management is reachable before designing network migrations.
1. Confirm exact board ID, revision, partition layout, running release, package architecture, compatible SDK, kernel ABI and supported image profile. LuCI disk space is not the raw flash capacity.
2. Confirm a private backup, known-good image, model-specific recovery instructions and independent management access. Schedule downtime or use isolated spare hardware.
3. Pin and verify build inputs and package dependencies. Test a removable package first. Store package manifests, hashes, sizes and test evidence. Do not distribute secrets, customer data, private keys or developer configuration.
4. Only then add a manually triggered image build. Validate model and layout, image size and upgrade compatibility. Never override a mismatch. Review licenses and source obligations before distribution.
5. Test keep-settings upgrade, clean reset and recovery on lab hardware. No auto-flash or automatic publication.

Gate 4 was opened by the owner on 2026-12-23, who asked for the image. Building it is not a permission to write it to the router. See [docs/IMAGE.md](../docs/IMAGE.md).

## Offline reference check

The Filogic SDK job downloads a stock sysupgrade reference into temporary storage. Run bash firmware/check-update.sh cudy_wr3000s-v1 profiles.json "$candidate" with the original release basename. Only the exact pinned release metadata, reference profile, image class, name and SHA-256 may match. The profile is a CI test input. It does not identify the installed board or bootloader. Unknown and ubootmod requests are rejected. The script never writes firmware, grants update permission or establishes flash capacity. Never use a prior comparison to authorize another file or a later install.

The clean-install guest checks TCP listeners, the default ZeroTier UDP port and absence of ZeroTier configuration before enrollment on both installation paths and after upgrade. Remote access remains disabled. Neither package removal nor rebooting a ramdisk verifies factory reset of an integrated device. Keep target image, overlay recovery and post-reset software retention open until the physical gates above are satisfied. Revert this comparison and the two guest assertions as a unit to restore the previous CI workflow.

In the generic fresh guest only, the lab provisions real private state on a dedicated 4 MiB tmpfs. Discard that mount, verify absence of both stores and TLS identity, compare installed executables and default configuration, then require a new key and the normal enrollment tests. Require KAHAF_DATA_DISCARD_PASS and three remote-off checks per boot. This tests software and data separation. It does not exercise the physical reset button, real overlay, bootloader or sysupgrade.
