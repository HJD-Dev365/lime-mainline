#!/bin/sh
# Start the Phosh session for the autologin user.
#
# The DSI panel + msm DRM driver are loaded late (by /etc/local.d/display.start,
# because loading msm during udev coldplug makes the DSI command DMA time out).
# Wait for the real msm DRM card here (NOT in greetd's start_pre: local.d runs
# with "after *", so a greetd that waits for msm deadlocks the boot).
exec >/tmp/phosh-session.log 2>&1
echo "=== date: $(date) ==="

# WebKitGTK's bubblewrap sandbox fails on this kernel ("Can't mount proc on
# /proc: Operation not permitted"), which makes Epiphany abort at startup.
# Disable the sandbox for this hobby port so the browser works.
export WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1
export WEBKIT_FORCE_SANDBOX=0

MSM_CARD=""
i=0
while [ "$i" -lt 150 ]; do
	for dir in /sys/class/drm/card[0-9]*; do
		[ -e "$dir/device/uevent" ] || continue
		if grep -q "DRIVER=msm" "$dir/device/uevent" 2>/dev/null; then
			name=$(basename "$dir")
			status=$(cat "/sys/class/drm/${name}-DSI-1/status" 2>/dev/null)
			if [ "$status" = "connected" ]; then
				MSM_CARD="/dev/dri/$name"
				echo "phosh wrapper: using msm DRM card $MSM_CARD after ${i}s"
				break 2
			fi
		fi
	done
	sleep 1
	i=$((i + 1))
done
if [ -n "$MSM_CARD" ]; then
	export WLR_DRM_DEVICES="$MSM_CARD"
	# leave the boot log visible for a moment before the compositor takes over
	sleep 2
else
	echo "phosh wrapper: WARNING no connected msm DRM card after ${i}s"
fi
# Allow wlroots to fall back to software rendering if the Adreno GPU failed
# to initialise this boot, while still using hardware rendering when it works.
export WLR_RENDERER=pixman
export WLR_RENDERER_ALLOW_SOFTWARE=1
export GSK_RENDERER=cairo
export LIBGL_ALWAYS_SOFTWARE=1
exec phosh-session
