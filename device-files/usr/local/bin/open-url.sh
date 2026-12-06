#!/bin/sh
P=$(pgrep -x phosh | head -1)
[ -n "$P" ] || exit 1
# copy the whole environment of the running phosh session
while IFS= read -r -d '' kv; do
    case "$kv" in
        XDG_CURRENT_DESKTOP=*|XDG_SESSION_TYPE=*|XDG_SESSION_DESKTOP=*) ;;
        *) export "$kv" ;;
    esac
done < /proc/$P/environ
export XDG_CURRENT_DESKTOP=GNOME XDG_SESSION_DESKTOP=GNOME XDG_SESSION_TYPE=wayland
exec epiphany "$1"
