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

# Official open-source DeepSeek client (chat-demo) as a graphical app
rm -rf /usr/share/lime-deepseek
cp -r "$HERE/app/chat-demo" /usr/share/lime-deepseek
install -Dm755 "$HERE/app/lime-deepseek-app.py" /usr/local/bin/lime-deepseek
install -Dm755 "$HERE/app/show-keyboard.sh" /usr/local/bin/show-keyboard.sh
install -Dm755 "$HERE/app/lime-ai-server.py" /usr/local/lib/lime-ai-server.py
install -Dm644 "$HERE/app/assistant.html" /usr/share/lime-deepseek/assistant.html
install -Dm644 "$HERE/app/io.github.deepseek.ChatDemo.desktop" \
	/usr/share/applications/io.github.deepseek.ChatDemo.desktop
install -Dm644 "$HERE/app/io.github.deepseek.ChatDemo.svg" \
	/usr/share/icons/hicolor/scalable/apps/io.github.deepseek.ChatDemo.svg

# The hobby-port CA store is incomplete; install the full Mozilla bundle so
# the WebKit client can reach api.deepseek.com over TLS.
if [ -f "$HERE/etc/ca-certificates.crt" ]; then
	if [ ! -f /etc/ssl/certs/ca-certificates.crt.orig-broken ]; then
		cp /etc/ssl/certs/ca-certificates.crt \
			/etc/ssl/certs/ca-certificates.crt.orig-broken 2>/dev/null || true
	fi
	install -Dm644 "$HERE/etc/ca-certificates.crt" \
		/etc/ssl/certs/ca-certificates.crt
fi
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

echo "Installed.  Apps: 'Lime 特供版' (CPU/GPU), 'Lime AI 助手', 'DeepSeek'"
echo "WARNING: overclocking can damage the device. Use at your own risk."
