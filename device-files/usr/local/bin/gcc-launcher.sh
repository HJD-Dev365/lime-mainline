#!/bin/sh
# gnome-control-center refuses to start on non-GNOME desktops (Phosh);
# spoof the desktop name so the full network/Wi-Fi panel works.
export XDG_CURRENT_DESKTOP=GNOME
export XDG_SESSION_DESKTOP=GNOME
exec gnome-control-center "$@"
