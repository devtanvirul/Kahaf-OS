# Build and recovery gates
Keep the running upstream DHCP path and LAN4 personal/recovery path unchanged. Do not reconfigure the downstream router. Confirm its AP/router mode, uplink port and whether management is reachable before designing network migrations.
1. Confirm exact board ID, revision, partition layout, running release, package architecture, compatible SDK, kernel ABI and supported image profile. LuCI disk space is not the raw flash capacity.
2. Confirm a private backup, known-good image, model-specific recovery instructions and independent management access. Schedule downtime or use isolated spare hardware.
3. Pin and verify build inputs and package dependencies. Test a removable package first. Store package manifests, hashes, sizes and test evidence. Do not distribute secrets, customer data, private keys or developer configuration.
4. Only then add a manually triggered image build. Validate model and layout, image size and upgrade compatibility. Never override a mismatch. Review licenses and source obligations before distribution.
5. Test keep-settings upgrade, clean reset and recovery on lab hardware. No auto-flash or automatic publication.
