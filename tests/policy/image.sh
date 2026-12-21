url=https://downloads.openwrt.org/releases/25.12.6/targets/armsr/armv8/openwrt-25.12.6-armsr-armv8
for f in generic-kernel.bin rootfs.cpio.gz; do
    curl -fsSL --retry 3 --max-time 120 "$url-$f" -o "$f"
done
echo '2b9ce48df5536e993ee691339057828488e4a31be9c2bb5d3f6120f1135fcbb0  generic-kernel.bin
3b2650b0ec84980258a28e45c869d7915d7dc33c2b66d850a01f2b1edc761379  rootfs.cpio.gz' | sha256sum -c -
