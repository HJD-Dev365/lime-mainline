#!/bin/sh
# lime-flash.sh - flash a Xiaomi Redmi 9T / Note 9 4G (lime, SM6115) with
# the postmarketOS/Nura mainline images.
#
# Usage: ./lime-flash.sh [boot.img] [rootfs.img|rootfs.img.xz]
#        ./lime-flash.sh --help
#
# Defaults: lime-boot.img and lime-rootfs.img (or .xz) next to this script.
set -e

usage() {
    tail -n +2 "$0" | awk '/^#/ { sub(/^# ?/, ""); print; next } { exit }'
    exit 0
}
case "$1" in -h|--help) usage ;; esac

DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BOOT=${1:-$DIR/lime-boot.img}
ROOT=${2:-$DIR/lime-rootfs.img}

if [ ! -f "$BOOT" ]; then
    echo "error: boot image not found: $BOOT" >&2
    exit 1
fi
if [ ! -f "$ROOT" ] && [ -f "$ROOT.xz" ]; then
    echo "== decompressing $ROOT.xz (takes a while) =="
    unxz -k "$ROOT.xz"
fi
if [ ! -f "$ROOT" ]; then
    echo "error: rootfs image not found: $ROOT (or $ROOT.xz)" >&2
    exit 1
fi

echo "== images =="; ls -l "$BOOT" "$ROOT"
command -v fastboot >/dev/null 2>&1 || { echo "error: fastboot not in PATH" >&2; exit 1; }
if ! fastboot devices 2>/dev/null | grep -q .; then
    echo "error: no device in fastboot mode." >&2
    echo "power off, then hold volume-down + power until fastboot appears." >&2
    exit 1
fi
echo "== device =="; fastboot devices

cat <<'WARN'
WARNING
  - this wipes boot and userdata (all Android data in userdata)
  - the bootloader is NOT touched
  - dtbo must be erased for the mainline DTB to be used
WARN
printf "Continue? [y/N] "; read -r ans
case "$ans" in y|Y) ;; *) echo aborted; exit 0 ;; esac

echo "== erase dtbo =="
fastboot erase dtbo || true
echo "== flash boot =="; fastboot flash boot "$BOOT"
echo "== flash userdata =="; fastboot flash userdata "$ROOT"
echo "== reboot =="; fastboot reboot
cat <<'DONE'

Done. First boot:
  - screen stays black for ~20 s (panel is loaded late on purpose)
  - SSH over USB: ssh user@172.16.42.1  (password 147147)
DONE
