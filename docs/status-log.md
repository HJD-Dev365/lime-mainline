# lime mainline port — progress log

Public progress log for the Xiaomi Redmi 9T / Redmi Note 9 4G (`lime`) mainline
Linux / postmarketOS port. Newest entries first.

## 2026-12-06 — touch, Phosh, battery, About page

- **Touchscreen works.** Root causes: GENI SPI drops tx-only transfers (writes
  must be full-duplex) and re-selecting the xdata page in the IRQ handler
  corrupts the event stream. Coordinates verified against all four corners.
  See [touch-spi-debug-report.md](touch-spi-debug-report.md).
- **Phosh desktop** with greetd autologin; compositor forced onto the msm DRM
  card, freedreno FD610 hardware acceleration.
- **On-screen keyboard** fixed (stevia D-Bus service), **Wi-Fi password
  dialogs** via nm-applet, campus captive portals work through Epiphany.
- **Battery indicator** via a new `lime_batt.ko` (PMI632 ADC → power_supply).
- **About page** completed (device, Snapdragon 662, memory, disk, GPU, kernel).
- Boot image variant with plymouth boot animation (`splash` cmdline).
- Release **v0.2** published with boot images, console rootfs and device files.
- Known issues: display brightness path, WPA3-only hotspots, audio not started,
  white simpledrm phase during boot.

## 2026-12-01 — first public images (v0.1)

- Bootable pmOS image (boot + userdata), display working (late msm load to avoid
  the DSI command-DMA timeout), USB networking + SSH.
- Touch driver ported and loading, but firmware download blocked (later solved
  by the full-duplex write discovery).
- Release **v0.1** published.

## 2026-11-22 — bring-up

- Device tree, panels (NT36672D Xinli v2), backlight (PM6125 LPG), USB,
  UFS, SSH, WiFi regulator investigation.
- Kernel packaging through pmbootstrap (`linux-nura-qcom-sm61x5` 7.2.3).
- Stock partitions (boot/dtbo/persist/modemst/fsg/vbmeta) backed up with sha512.

## Known documentation

- [touch-spi-debug-report.md](touch-spi-debug-report.md) — full touch SPI
  investigation and resolution
- [ui-battery-about.md](ui-battery-about.md) — graphical stack, battery gauge,
  About page, boot splash
- [touch-port-status.md](touch-port-status.md) — touch driver implementation
  details (register map, module parameters, protocol)
