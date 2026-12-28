#!/usr/bin/env bash
# Builds the Android app without Gradle: Rust, javac and the tools of the SDK.
#   build.sh OUT.apk            signed with the owner's key, see README.md
#   build.sh --test OUT.apk     signed with a key made up for this one build
# KAHAF_ABIS chooses the processors. x86_64 is for emulators only.
set -euo pipefail
cd "$(dirname "$0")"
test_build=
if [[ ${1:-} == --test ]]; then test_build=1; shift; fi
out=$(realpath -m "${1:?name of the new APK}")
sdk=${ANDROID_HOME:?folder of the Android SDK}
ndk=${ANDROID_NDK_HOME:-$(ls -d "$sdk"/ndk/* | sort -V | tail -1)}
tools=$(ls -d "$sdk"/build-tools/36.* | sort -V | tail -1)
platform=$sdk/platforms/android-36/android.jar
bin=$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin
version=$(sed -n 's/^version = "\(.*\)"$/\1/p' core/Cargo.toml | head -1)
IFS=. read -r major minor patch <<<"$version"
code=$((major * 10000 + minor * 100 + patch))
rm -rf build
mkdir -p build/{classes,dex,apk}

for abi in ${KAHAF_ABIS:-arm64-v8a armeabi-v7a}; do
    case $abi in
        arm64-v8a) target=aarch64-linux-android cc=aarch64-linux-android29-clang ;;
        armeabi-v7a) target=armv7-linux-androideabi cc=armv7a-linux-androideabi29-clang ;;
        x86_64) target=x86_64-linux-android cc=x86_64-linux-android29-clang ;;
        *) echo "Unknown processor $abi" >&2; exit 1 ;;
    esac
    name=${target//-/_}
    # Pages of 16 KB, which newer phones have. No path of this computer inside.
    env "CARGO_TARGET_${name^^}_LINKER=$bin/$cc" "CC_$name=$bin/$cc" "AR_$name=$bin/llvm-ar" \
        "CARGO_TARGET_${name^^}_RUSTFLAGS=-Clink-arg=-Wl,-z,max-page-size=16384 --remap-path-prefix=$HOME=/build --remap-path-prefix=$PWD=/kahaf" \
        cargo build --manifest-path core/Cargo.toml --release --locked --lib --target "$target"
    install -D "core/target/$target/release/libkahaf.so" "build/apk/lib/$abi/libkahaf.so"
done

"$tools/aapt2" compile --dir app/res -o build/res.zip
"$tools/aapt2" link -I "$platform" --manifest app/AndroidManifest.xml --min-sdk-version 29 --target-sdk-version 36 \
    --version-name "$version" --version-code "$code" --java build/gen -o build/base.apk build/res.zip
javac -Xlint:all -Xlint:-options -Werror --release 17 -encoding UTF-8 -cp "$platform" -d build/classes \
    $(find app/java build/gen -name '*.java')
"$tools/d8" --release --min-api 29 --lib "$platform" --output build/dex $(find build/classes -name '*.class')
cp build/base.apk build/all.apk
(cd build/dex && zip -q -X ../all.apk classes.dex)
# Not packed: Android then runs the library from inside the APK.
(cd build/apk && zip -q -X -0 -r ../all.apk lib)
"$tools/zipalign" -P 16 -f 4 build/all.apk build/ready.apk

if [[ $test_build ]]; then
    rm -f build/test.p12
    keytool -genkeypair -keystore build/test.p12 -storetype PKCS12 -storepass kahaf-test -alias test -keyalg EC -groupname secp256r1 \
        -validity 30 -dname "CN=Kahaf test build" >/dev/null 2>&1
    export KAHAF_KEYSTORE=$PWD/build/test.p12 KAHAF_KEYSTORE_PASSWORD=kahaf-test
fi
: "${KAHAF_KEYSTORE:?file with the signing key}" "${KAHAF_KEYSTORE_PASSWORD:?its password}"
export KAHAF_KEYSTORE_PASSWORD
"$tools/apksigner" sign --ks "$KAHAF_KEYSTORE" --ks-type PKCS12 --ks-pass env:KAHAF_KEYSTORE_PASSWORD \
    --min-sdk-version 29 --v4-signing-enabled false --out "$out" build/ready.apk
"$tools/apksigner" verify --min-sdk-version 29 "$out"
echo "$out $(stat -c %s "$out") bytes, version $version"
