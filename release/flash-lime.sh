#!/bin/sh
# flash Xiaomi Redmi 9T / Note 9 4G (lime) with the v0.1 mainline images.
set -e
DIR=$(dirname "$0")
BOOT="$DIR/lime-boot-v0.1.img"
ROOT="$DIR/lime-rootfs-v0.1.img"

[ -f "$BOOT" ] || { echo "missing $BOOT"; exit 1; }
if [ ! -f "$ROOT" ] && [ -f "$ROOT.xz" ]; then
    echo "decompressing rootfs (this takes a while)..."
    unxz -k "$ROOT.xz"
fi
[ -f "$ROOT" ] || { echo "missing $ROOT (or .xz)"; exit 1; }

echo "=== device check ==="
fastboot devices
printf "This WILL WIPE boot and userdata. Continue? [y/N] "
read ans
[ "$ans" = "y" ] || [ "$ans" = "Y" ] || exit 0

fastboot erase dtbo
fastboot flash boot "$BOOT"
fastboot flash userdata "$ROOT"
fastboot reboot
echo "Done. First boot: screen black ~20 s, then SSH user@172.16.42.1 (password 147147)."
