# Device configuration files for Xiaomi lime (mainline pmOS)

These files add/tune the user-facing features on top of a plain pmOS console
rootfs:

- **Phosh graphical desktop** (autologin via greetd, msm DRM selection)
- **On-screen keyboard** (stevia D-Bus activation + autostart)
- **Wi-Fi password dialogs** (nm-applet as NetworkManager secret agent)
- **Battery indicator** (`lime_batt.ko`: PMI632 ADC → power_supply)
- **About page** (processor name from a display-only /proc/cpuinfo overlay)
- **Blank-screen / touch keep-alive** (console blanking disabled, touch loaded
  after the panel is up)
- **Browser fixes**: WebKitGTK's bwrap sandbox fails on this kernel
  (`Can't mount proc on /proc`), so `run-phosh.sh` disables it for the session;
  time-sync makes HTTPS work after every boot (the RTC resets to 1970)

## Usage

On the device (root):

```sh
./install-phosh.sh          # optional: install the graphical stack
./apply-device-files.sh     # copy configs, install module, enable services
reboot
```

After reboot: Phosh starts automatically, touch and battery work, Settings →
About (or the "关于本机" icon) shows full device information.

## Files

| Path | Purpose |
|---|---|
| `etc/modprobe.d/novatek-touch.conf` | touch driver options (full-duplex writes, vendor event reads) |
| `etc/local.d/display.start` | load panel+msm late (avoids DSI command DMA timeout), keep panel awake |
| `etc/local.d/touch.start` | load the NT36672A touch driver after the panel |
| `etc/local.d/cpuinfo.start` | bind-mount `/etc/cpuinfo.models` over `/proc/cpuinfo` for the About page |
| `etc/local.d/time-sync.start` | set the clock from HTTP Date headers after boot (no RTC) so HTTPS/TLS works; retries in the background for ~10 min because the `local` service runs before WiFi connects |
| `usr/local/bin/lime-time-sync.sh` | one-shot clock sync (HTTP Date headers, then one-shot NTP) used by time-sync.start and the NM dispatcher |
| `etc/NetworkManager/dispatcher.d/90-lime-time-sync` | on connection up / dhcp change, sync the clock again if it is still 1970 |
| `etc/local.d/brightness-guard.start` | start the brightness floor guard (below) |
| `etc/elogind/logind.conf` | elogind only reads `/etc/elogind/logind.conf`; without it the default `HandlePowerKey=poweroff` makes a short power press during boot power the phone off (looks like a boot loop) → set `HandlePowerKey=ignore` |
| `etc/init.d/greetd` | greetd OpenRC service (does not block `local` boot scripts) |
| `etc/phrog/greetd-config.toml` | autologin session: run `run-phosh.sh` as the user |
| `usr/local/bin/run-phosh.sh` | wait for the msm DRM card, then start Phosh |
| `usr/local/bin/brightness-guard.sh` | poll backlight brightness and clamp `0 → 1` so the minimum slider position does not turn the screen off |
| `usr/local/bin/gcc-launcher.sh` | run gnome-control-center under Phosh (spoof desktop name) |
| `usr/local/bin/nm-editor.sh` | launch nm-connection-editor |
| `usr/local/bin/show-keyboard.sh` | force-show the on-screen keyboard (web content workaround) |
| `usr/local/bin/open-url.sh` | open a URL in Epiphany inside the running session |
| `usr/share/applications/*.desktop` | "设置（Wi-Fi/网络）", "WiFi 密码设置", "关于本机", "显示键盘" |
| `usr/share/dbus-1/services/sm.puri.OSK0.service` | phosh-osk-stevia D-Bus activation |
| `modules/lime_batt.ko` | prebuilt battery module (kernel 7.2.3-sm61x5) |
