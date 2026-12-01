#!/bin/bash
# Build the Novatek NT36xxx SPI touchscreen module (novatek-nt36xxx-spi.ko)
# for the Xiaomi lime (SM6115) kernel linux-nura-qcom-sm61x5 7.2.3-r1.
#
# The resulting .ko must have vermagic exactly:
#   7.2.3-sm61x5 SMP preempt mod_unload aarch64
#
# IMPORTANT: scripts/setlocalversion appends a "+" when the kernel tree is a
# dirty git worktree, which would turn the vermagic into "7.2.3-sm61x5+".
# This script temporarily hides .git (restored via trap) so the release
# string matches the running kernel.
#
# Usage: ./scripts/build-touch-module.sh [tag]   (e.g. v3 -> touch-out/...-v3.ko)
set -euo pipefail
TAG="${1:-}"
cd "$(dirname "$0")/.."
TOP=$(pwd)
KDIR="$TOP/src/linux-7.2.3"
BOUT="$TOP/build-ko"
OUT="$TOP/touch-out"

# 1. build config from the r1 kernel package shipped by pmbootstrap
APK=$(ls "$TOP"/artifacts/*display-working/apks/linux-nura-qcom-sm61x5-7.2.3-r1.apk 2>/dev/null | head -1)
if [ -z "$APK" ]; then
	APK=$(ls /root/.local/var/pmbootstrap/packages/edge/aarch64/linux-nura-qcom-sm61x5-7.2.3-r1.apk 2>/dev/null | head -1)
fi
[ -n "$APK" ] && [ -e "$APK" ] || { echo "r1 kernel apk not found"; exit 1; }

mkdir -p "$BOUT"
rm -rf /tmp/r1-cfg && mkdir -p /tmp/r1-cfg
tar -xzf "$APK" -C /tmp/r1-cfg boot/config 2>/dev/null
cp /tmp/r1-cfg/boot/config "$BOUT/.config"

# 2. enable the module, disable signing (target kernel has no MODULE_SIG_FORCE)
"$KDIR/scripts/config" --file "$BOUT/.config" \
	-m TOUCHSCREEN_NOVATEK_NT36XXX_SPI -d MODULE_SIG_ALL
make -C "$KDIR" O="$BOUT" ARCH=arm64 LLVM=1 olddefconfig >/dev/null

# 3. hide .git so the release/vermagic stays "7.2.3-sm61x5" (no "+")
GITDIR="$KDIR/.git"
HIDDEN=""
if [ -e "$GITDIR" ]; then
	mv "$GITDIR" /tmp/linux-git.bak.build
	HIDDEN=1
fi
restore_git() {
	if [ -n "$HIDDEN" ] && [ -e /tmp/linux-git.bak.build ]; then
		mv /tmp/linux-git.bak.build "$GITDIR"
	fi
}
trap restore_git EXIT

rm -f "$BOUT/include/generated/utsrelease.h" "$BOUT/include/config/kernel.release"
make -C "$KDIR" O="$BOUT" ARCH=arm64 LLVM=1 -j"$(nproc)" modules_prepare >/dev/null

# 4. build the external module (no Module.symvers from a full kernel build is
#    available, so downgrade modpost unresolved-symbol errors to warnings;
#    scripts/check-ko-symbols.sh verifies them against the target System.map)
make -C "$KDIR" O="$BOUT" ARCH=arm64 LLVM=1 -j"$(nproc)" \
	M=drivers/input/touchscreen/novatek KBUILD_MODPOST_WARN=1 modules

# 5. build the DTB with the touch node as well
make -C "$KDIR" O="$BOUT" ARCH=arm64 LLVM=1 -j"$(nproc)" qcom/sm6115-xiaomi-lime.dtb

# 6. copy artifacts
mkdir -p "$OUT"
if [ -n "$TAG" ]; then
	cp "$KDIR/drivers/input/touchscreen/novatek/novatek-nt36xxx-spi.ko" \
		"$OUT/novatek-nt36xxx-spi-$TAG.ko"
else
	cp "$KDIR/drivers/input/touchscreen/novatek/novatek-nt36xxx-spi.ko" "$OUT/"
fi
cp "$BOUT/arch/arm64/boot/dts/qcom/sm6115-xiaomi-lime.dtb" "$OUT/sm6115-xiaomi-lime-touch.dtb"
(cd "$OUT" && sha256sum * > SHA256SUMS)

echo "--- built:"
modinfo "$OUT/novatek-nt36xxx-spi.ko" | grep -E 'vermagic|^name'
echo "expected: vermagic 7.2.3-sm61x5 SMP preempt mod_unload aarch64"
ls -la "$OUT"
