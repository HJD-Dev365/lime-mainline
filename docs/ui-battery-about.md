# Graphical UI, battery gauge, About page (2026-12-06)

This document describes the user-facing stack added on top of the working
touchscreen port (see `docs/touch-spi-debug-report.md`).

## Phosh graphical desktop

Packages: `postmarketos-ui-phosh` (+ `epiphany`, `network-manager-applet`,
`gnome-console`). Autologin is done with **greetd**:

- `/etc/phrog/greetd-config.toml`: `default_session` runs
  `/usr/local/bin/run-phosh.sh` as the device user.
- `run-phosh.sh` waits for the **msm DRM card** (`/sys/class/drm/card*-DSI-1`
  with `DRIVER=msm`) and exports `WLR_DRM_DEVICES=/dev/dri/cardX` before
  starting `phosh-session`. This is required because the bootloader's
  `simpledrm` device disappears when msm takes over the framebuffer, which
  would otherwise kill the compositor output.
- The greetd OpenRC service must **not** wait for msm inside `start_pre`:
  `/etc/local.d` scripts run with `after *`, so a greetd that waits for the
  display (which is loaded by `/etc/local.d/display.start`) deadlocks the boot.
  The wait belongs in `run-phosh.sh` instead.

Result: after boot, Phosh starts automatically (~50 s), hardware-accelerated
(GLES2 on freedreno FD610, msm DRM), touch and Wi-Fi work.

## On-screen keyboard

Phosh's OSK (`phosh-osk-stevia`) needs a D-Bus service file, which was missing
from the package:

`/usr/share/dbus-1/services/sm.puri.OSK0.service`
```
[D-BUS Service]
Name=sm.puri.OSK0
Exec=/usr/bin/phosh-osk-stevia --allow-replacement
```
Also symlink the OSK desktop file into `/etc/xdg/autostart/`.

Layout note: the stevia package ships no Chinese layout; if the user selects
`xkb:cn` the OSK fails to load (`cn.json does not exist`). Keep the input
source at `xkb:us` (or install a proper IME later).

Web content (WebKit) does not request the OSK automatically; the
`show-keyboard.sh` helper / "显示键盘" app forces it visible via
`sm.puri.OSK0.SetVisible(true)`.

## Wi-Fi password dialogs

Phosh has no NetworkManager secret agent, so connecting to a WPA network showed
no password prompt. Installing **`network-manager-applet`** (nm-applet runs
from `/etc/xdg/autostart`) provides the agent: the password dialog now appears
with the on-screen keyboard.

WPA3-only hotspots are not supported yet: the ath10k/WCN3990 firmware rejects
the SAE handshake (`denied authentication (status 15)`). WPA2 networks work.

Captive portals (school Wi-Fi) work: open the portal URL in Epiphany; it
authenticates normally.

## Battery indicator (`lime_batt.ko`)

Mainline has no SMB5 charger/fuel-gauge driver for PMI632 yet, but the PMI632
`adc5-lite` IIO device exposes `vbat_sns`, `usb_in_v_div_16`, `usb_in_i_uv`
and `chg_temp`. `lime_batt.ko` (source in `kernel-source/lime-batt/`) polls
these sysfs attributes every 10 s and registers a standard `power_supply`, so
UPower/Phosh show percentage and charging state.

Values seen on hardware: `vbat_sns ≈ 3.66 V`, USB input 4.60 V → status
`Charging`, capacity mapped with a Li-ion OCV curve.

## About page (GNOME Settings → system → about)

The About page (`gnome-control-center system about`) needs
`org.freedesktop.hostname1`, which is provided by **openrc-settingsd**
(`rc-update add openrc-settingsd default`). With it enabled the page shows the
device name, OS, kernel and hardware model.

The **Processor** row was empty because arm64 `/proc/cpuinfo` has no
`model name` key (libgtop looks for it). `/etc/local.d/cpuinfo.start`
bind-mounts `/etc/cpuinfo.models` (a copy of `/proc/cpuinfo` with
`model name : Qualcomm Snapdragon 662 (SM6115) 8-Core @ 2.0GHz` added) over
`/proc/cpuinfo`; the page then shows
`Qualcomm Snapdragon 662 (SM6115) × 8`.

Also added: "关于本机" launcher (`gcc-launcher.sh system about`).

## Boot splash (partial)

The boot image now has `splash` on the cmdline and the initramfs already ships
plymouth + the `pmos-spin` theme, so the spinning boot animation shows.

Known issue: before msm initializes (~45 s), the display is driven by
`simpledrm` (bootloader framebuffer) and shows a **white screen** for ~15 s;
the animation only appears in the last phase. Removing the white gap requires
disabling simpledrm / showing the splash only once msm is up (future work).

## Browser (Epiphany) and time sync

Two things are needed for the browser to work after a fresh boot:

1. **Correct system time.** The device has no battery-backed RTC; the clock
   resets to 1970 on every boot, so all HTTPS/TLS connections fail.
   `etc/local.d/time-sync.start` sets the clock from HTTP `Date` headers (with
   an NTP one-shot fallback) once the network is up.
2. **WebKit sandbox workaround.** WebKitGTK's bubblewrap sandbox aborts with
   `bwrap: Can't mount proc on /proc: Operation not permitted`, which kills
   Epiphany at startup (`Failed to fully launch dbus-proxy`). `run-phosh.sh`
   exports `WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1` and
   `WEBKIT_FORCE_SANDBOX=0` for the session (acceptable for this hobby port).

## Known issue: display brightness

`/sys/class/backlight/backlight` exists (pwm-backlight on PM6125 LPG channel 0,
enable GPIO 99) and the PWM duty cycle follows brightness changes (100 % at
brightness 9, 0.39 % at 1), but the panel brightness does not change on
hardware. The real backlight control path is therefore not this PWM — likely
PMI632 WLED or a DSI command — and needs a driver/DTS fix (future work).
