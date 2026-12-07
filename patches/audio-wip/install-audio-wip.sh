#!/bin/sh
# Install and load the experimental WCD9375 audio modules on the lime device.
# Usage: ./install-audio-wip.sh /path/to/lime-audio-modules-v2.tar.gz
set -e
[ "$(id -u)" = 0 ] || { echo "run as root"; exit 1; }
TAR="${1:?module tarball path}"
HERE=$(cd "$(dirname "$0")" && pwd)

echo "== blacklist audio modules =="
cp "$HERE/blacklist-audio.conf" /etc/modprobe.d/blacklist-audio.conf

echo "== install modules =="
tar -xzf "$TAR" -C "/lib/modules/$(uname -r)/kernel/"
depmod -a

echo "== load modules =="
modprobe apr || true
modprobe q6core || true
modprobe q6afe || true
modprobe q6afe-dai || true
modprobe q6afe-clocks || true
modprobe q6adm || true
modprobe q6routing || true
modprobe q6asm || true
modprobe q6asm-dai || true
modprobe soundwire-bus || true
modprobe soundwire-qcom || true
modprobe snd-soc-lpass-macro-common || true
modprobe snd-soc-lpass-rx-macro || true
modprobe snd-soc-lpass-tx-macro || true
modprobe snd-soc-lpass-va-macro || true
modprobe snd-soc-wcd-mbhc || true
modprobe snd-soc-wcd-classh || true
modprobe snd-soc-wcd937x-sdw || true
modprobe snd-soc-qcom-common || true
modprobe snd-soc-qcom-sdw || true
modprobe snd-soc-qcom-offload-utils || true
modprobe snd-soc-sm8250 || true

echo "== state =="
dmesg | tail -40
echo "--- cards ---"
cat /proc/asound/cards 2>/dev/null || true
aplay -l 2>/dev/null || true
