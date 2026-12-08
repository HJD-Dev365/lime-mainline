#!/bin/sh
# Install the Lime Special Edition tuning app on the phone.
# Run as root ON THE DEVICE:  sh install.sh
# WARNING: enables GPU overclocking controls.  Use at your own risk.
set -e

HERE=$(dirname "$0")

install -Dm755 "$HERE/app/lime-oc-ctl" /usr/local/sbin/lime-oc-ctl
install -Dm755 "$HERE/app/lime-oc-app.py" /usr/local/bin/lime-oc
install -Dm755 "$HERE/app/lime-ai-app.py" /usr/local/bin/lime-ai
install -Dm755 "$HERE/app/lime-query" /usr/local/sbin/lime-query
install -Dm644 "$HERE/etc/ca-certificates.crt" /usr/share/lime-ai/ca-certificates.crt
install -Dm644 "$HERE/app/io.github.lime.SpecialEdition.desktop" \
	/usr/share/applications/io.github.lime.SpecialEdition.desktop
install -Dm644 "$HERE/app/io.github.lime.SpecialEdition.svg" \
	/usr/share/icons/hicolor/scalable/apps/io.github.lime.SpecialEdition.svg
install -Dm644 "$HERE/app/io.github.lime.SpecialEdition.AI.desktop" \
	/usr/share/applications/io.github.lime.SpecialEdition.AI.desktop
install -Dm644 "$HERE/app/io.github.lime.SpecialEdition.AI.svg" \
	/usr/share/icons/hicolor/scalable/apps/io.github.lime.SpecialEdition.AI.svg
install -Dm440 "$HERE/app/lime-oc-sudoers" /etc/sudoers.d/lime-oc

if command -v visudo >/dev/null 2>&1; then
	visudo -cf /etc/sudoers.d/lime-oc
fi
command -v gtk4-update-icon-cache >/dev/null 2>&1 && \
	gtk4-update-icon-cache -f /usr/share/icons/hicolor 2>/dev/null || true
command -v update-desktop-database >/dev/null 2>&1 && \
	update-desktop-database /usr/share/applications 2>/dev/null || true

echo "Installed.  Open 'Lime 特供版' from the app grid."
echo "WARNING: overclocking can damage the device. Use at your own risk."
