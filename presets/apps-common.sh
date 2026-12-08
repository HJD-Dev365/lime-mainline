#!/bin/sh
# 普通版（通用发行）预装日常应用。
# 在设备上以 root 运行：sh apps-common.sh
set -e

apk add --no-progress \
	gnome-calendar \
	gnome-weather \
	gnome-sound-recorder \
	megapixels \
	firefox

echo "日常应用已安装：日历 / 天气 / 录音机 / 相机(Megapixels) / Firefox"
