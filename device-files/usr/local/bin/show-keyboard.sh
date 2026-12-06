#!/bin/sh
# Manually show the Phosh on-screen keyboard (stevia).
# Workaround for apps whose web views do not request the OSK automatically.
P=$(pgrep -x phosh | head -1)
[ -n "$P" ] || exit 1
while IFS= read -r -d '' kv; do
    case "$kv" in
        XDG_CURRENT_DESKTOP=*|XDG_SESSION_TYPE=*) ;;
        *) export "$kv" ;;
    esac
done < /proc/$P/environ
exec gdbus call --session --dest sm.puri.OSK0 --object-path /sm/puri/OSK0 \
    --method sm.puri.OSK0.SetVisible true
