#!/bin/sh
# Manually show/hide the Phosh on-screen keyboard (phosh-osk-stevia).
#
# Workaround: Alpine's GTK4 ships only the ibus/uim IM modules, so
# Wayland text-input (and therefore automatic OSK popup) does not work in
# WebKitGTK.  The Lime DeepSeek wrapper calls this script when a text field
# inside the page gets/loses focus.
ACTION=${1:-show}
P=$(pgrep -x phosh | head -1)
[ -n "$P" ] || exit 1
while IFS= read -r -d '' kv; do
    case "$kv" in
        XDG_CURRENT_DESKTOP=*|XDG_SESSION_TYPE=*) ;;
        *) export "$kv" ;;
    esac
done < /proc/$P/environ
case "$ACTION" in
    hide|false|0) VIS=false ;;
    *) VIS=true ;;
esac
exec gdbus call --session --dest sm.puri.OSK0 --object-path /sm/puri/OSK0 \
    --method sm.puri.OSK0.SetVisible "$VIS"
