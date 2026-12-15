#!/bin/sh
# Brightness floor guard for lime (2026-12-15).
# The Phosh brightness slider (and the lime-query helper) can write 0 to the
# backlight, which switches the panel off.  Poll and clamp 0 -> 1 so the
# minimum slider position stays visible (1 = dimmest).
BL=/sys/class/backlight/backlight/brightness
while [ -e "$BL" ]; do
	b=$(cat "$BL" 2>/dev/null)
	if [ "$b" = "0" ]; then
		echo 1 > "$BL" 2>/dev/null
	fi
	sleep 0.3 2>/dev/null || sleep 1
done
