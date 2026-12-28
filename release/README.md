# The finished app

`kahaf-app-….apk` is the Android app of [mobile/](../mobile/README.md), built with `mobile/build.sh` and signed by the owner's key. .github/workflows/release.yml puts it next to the .bin in a release. It has no address, code or password of any router inside, see `tests/mobile.sh`.

The key that signs it is never here. `signer.txt` holds the SHA-256 of its public certificate, which every signed APK shows to everybody. An APK with another signature is not published: `release/check.sh`, also run by the checks of every pull request.

For a new version: build and sign it, run `bash tests/mobile.sh release/NAME.apk`, replace the old file. There is only one APK here.
