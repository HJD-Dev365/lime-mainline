#!/bin/sh
# Apply the lime mainline device configuration (UI integration, battery module,
# About page, touch/display boot scripts) to a running pmOS rootfs.
#
# Usage (on the device, as root):
#   ./apply-device-files.sh
# Optional: install the graphical stack first with ./install-phosh.sh
set -e
[ "$(id -u)" = 0 ] || { echo "run as root"; exit 1; }
HERE=$(cd "$(dirname "$0")" && pwd)
KREL=$(uname -r)

echo "== copying configuration files =="
cp -a "$HERE/etc/." /etc/
cp -a "$HERE/usr/." /usr/
chmod 755 /etc/local.d/*.start /usr/local/bin/*.sh

echo "== installing lime-batt module =="
install -D -m 644 "$HERE/modules/lime_batt.ko" "/lib/modules/$KREL/extra/lime_batt.ko"
depmod -a
grep -q '^lime_batt' /etc/modules 2>/dev/null || echo lime_batt >> /etc/modules
modprobe lime_batt 2>/dev/null || true

echo "== enabling services =="
rc-update add openrc-settingsd default 2>/dev/null || true
rc-service openrc-settingsd start 2>/dev/null || true
rc-update add greetd default 2>/dev/null || true

echo "== refreshing desktop database =="
update-desktop-database /usr/share/applications 2>/dev/null || true

echo "done. Reboot recommended (or: rc-service greetd restart)"
