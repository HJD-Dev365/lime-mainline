#!/bin/bash
# Build a pmOS boot.img for xiaomi-lime from a kernel .apk + initramfs + dtb.
# This mimics what boot-deploy does inside pmbootstrap, but lets us iterate on
# the boot image alone (rootfs on userdata is untouched).
#
# Usage:
#   ./scripts/make-pmos-bootimg.sh <kernel.apk> <initramfs> <dtb> <output.img> [extra-cmdline]
#
# Example:
#   ./scripts/make-pmos-bootimg.sh \
#     /root/.local/var/pmbootstrap/packages/edge/aarch64/linux-nura-qcom-sm61x5-7.2.3-r3.apk \
#     ./artifacts/latest/initramfs \
#     ./artifacts/latest/sm6115-xiaomi-lime.dtb \
#     ./pmos-boot-r3.img
set -euo pipefail
cd "$(dirname "$0")/.."

APK="${1:?kernel apk}"
INITRAMFS="${2:?initramfs}"
DTB="${3:?dtb}"
OUT="${4:?output boot.img}"

EXTRA="${5:-}"
BASE_CMDLINE="console=tty0 console=ttyMSM0,115200n8 loglevel=7 log_buf_len=4M pmos_boot_uuid=ee6632b1-d840-4fec-8cfa-585afc220f50 pmos_root_uuid=19ab01b3-849a-4548-8813-7a37a8fef392 pmos_rootfsopts=defaults"
CMDLINE="$BASE_CMDLINE${EXTRA:+ $EXTRA}"

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/apk"
tar -xzf "$APK" -C "$TMP/apk" 2>/dev/null || true

KERNEL_GZ="$TMP/apk/boot/vmlinuz"
[ -e "$KERNEL_GZ" ] || { echo "no boot/vmlinuz inside $APK"; exit 1; }
gunzip -c "$KERNEL_GZ" > "$TMP/Image"

# Uncompressed Image (known-good on this ABL); header v2 with separate dtb.
mkbootimg \
	--base 0 \
	--kernel_offset 0x8000 \
	--ramdisk_offset 0x1000000 \
	--tags_offset 0x100 \
	--second_offset 0xf00000 \
	--dtb_offset 0x1f00000 \
	--pagesize 4096 \
	--header_version 2 \
	--os_version 13.0.0 --os_patch_level 2023-07 \
	--cmdline "$CMDLINE" \
	--kernel "$TMP/Image" \
	--ramdisk "$INITRAMFS" \
	--dtb "$DTB" \
	-o "$OUT"

echo "built: $OUT"
ls -la "$OUT"
sha256sum "$OUT"
