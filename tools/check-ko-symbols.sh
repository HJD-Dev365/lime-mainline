#!/bin/bash
# Verify that every undefined symbol used by a kernel module exists in the
# target kernel's System.map (extracted from the shipping kernel apk).
#
# Usage: ./scripts/check-ko-symbols.sh <module.ko> [kernel.apk]
set -euo pipefail
cd "$(dirname "$0")/.."
KO="${1:?module.ko}"
APK="${2:-}"
if [ -z "$APK" ]; then
	APK=$(ls artifacts/*display-working/apks/linux-nura-qcom-sm61x5-7.2.3-r1.apk 2>/dev/null | head -1)
fi
[ -n "$APK" ] || { echo "kernel apk not found"; exit 1; }

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
tar -xzf "$APK" -C "$TMP" boot/System.map 2>/dev/null

nm -u "$KO" | awk '{print $NF}' | sort -u > "$TMP/undef.txt"
missing=0
while read -r s; do
	case "$s" in __*) continue;; esac
	if ! grep -q " $s\$" "$TMP/boot/System.map"; then
		echo "MISSING in target kernel: $s"
		missing=$((missing + 1))
	fi
done < "$TMP/undef.txt"
echo "checked $(wc -l < "$TMP/undef.txt") symbols, missing: $missing"
[ "$missing" -eq 0 ]
