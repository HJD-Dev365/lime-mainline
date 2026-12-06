# v0.2 (2026-12-06) — touch, Phosh, battery, About page

Highlights:

- **Novatek NT36672A touchscreen works** (mainline): two root causes found —
  (1) GENI SPI silently drops tx-only transfers → all writes are full-duplex;
  (2) re-selecting the xdata page in the IRQ handler corrupts the event stream.
- **Phosh graphical desktop** with autologin (greetd), hardware-accelerated
  (freedreno FD610 / msm DRM).
- **On-screen keyboard** fixed (missing stevia D-Bus service), Wi-Fi password
  dialogs via nm-applet, captive-portal login works in Epiphany.
- **Battery indicator** via a new `lime_batt.ko` module (PMI632 ADC).
- **About page** filled in (device, SoC, memory, disk, GPU, kernel).
- Boot image with `splash` (plymouth animation; white simpledrm phase remains).
- Known issues: display brightness path, WPA3-only hotspots, audio (not yet).

Release assets:
- `lime-boot-v0.1.img` — boot image (display fixes)
- `lime-boot-v0.1-splash.img` — same + boot splash animation
- `lime-rootfs-v0.3-touch.img.xz` — console rootfs with working touch
- `device-files.tar.gz` — configs/scripts/ko to turn it into the GUI system
  (see `device-files/README.md`; needs internet on the device)
