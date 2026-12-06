#!/bin/sh
# Install the graphical stack (Phosh) on the lime pmOS console image.
# Needs working internet on the device (~1.5 GiB of packages).
set -e
[ "$(id -u)" = 0 ] || { echo "run as root"; exit 1; }
apk update
apk add postmarketos-ui-phosh epiphany network-manager-applet gnome-console
echo "graphical stack installed; run ./apply-device-files.sh next"
