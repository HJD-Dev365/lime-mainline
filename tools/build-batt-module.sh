#!/bin/bash
# Build lime-batt.ko (battery monitor via PMI632 IIO ADC) for the
# linux-nura-qcom-sm61x5 7.2.3 kernel (vermagic 7.2.3-sm61x5).
set -euo pipefail
TAG="${1:-}"
cd "$(dirname "$0")/.."
TOP=$(pwd)
KDIR="$TOP/src/linux-7.2.3"
BOUT="$TOP/build-ko"
OUT="$TOP/touch-out"

APK=$(ls "$TOP"/artifacts/*display-working/apks/linux-nura-qcom-sm61x5-7.2.3-r1.apk 2>/dev/null | head -1)
[ -n "$APK" ] && [ -e "$APK" ] || { echo "r1 kernel apk not found"; exit 1; }

mkdir -p "$BOUT" "$OUT"
rm -rf /tmp/r1-cfg && mkdir -p /tmp/r1-cfg
tar -xzf "$APK" -C /tmp/r1-cfg boot/config 2>/dev/null
cp /tmp/r1-cfg/boot/config "$BOUT/.config"
"$KDIR/scripts/config" --file "$BOUT/.config" -d MODULE_SIG_ALL >/dev/null
make -C "$KDIR" O="$BOUT" ARCH=arm64 LLVM=1 olddefconfig >/dev/null

GITDIR="$KDIR/.git"
HAD_GIT=0
if [ -d "$GITDIR" ]; then mv "$GITDIR" "$GITDIR.hidden"; HAD_GIT=1; fi
trap '[ "$HAD_GIT" = 1 ] && mv "$GITDIR.hidden" "$GITDIR" || true' EXIT

make -C "$KDIR" O="$BOUT" ARCH=arm64 LLVM=1 modules_prepare >/dev/null 2>&1 || true
make -C "$KDIR" O="$BOUT" ARCH=arm64 LLVM=1 M="$TOP/src/lime-batt" KBUILD_MODPOST_WARN=1 modules

NAME="lime_batt.ko"
[ -f "$TOP/src/lime-batt/$NAME" ] || { echo "missing $NAME"; exit 1; }
if [ -n "$TAG" ]; then
	cp "$TOP/src/lime-batt/$NAME" "$OUT/lime-batt-$TAG.ko"
	ls -la "$OUT/lime-batt-$TAG.ko"
else
	ls -la "$TOP/src/lime-batt/$NAME"
fi
