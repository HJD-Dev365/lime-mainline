# Xiaomi Redmi 9T / Redmi Note 9 4G (lime, SM6115) — mainline Linux / postmarketOS (Nura) port

Work-in-progress mainline Linux port for the Xiaomi Redmi 9T / Redmi Note 9 4G
(`lime`, Qualcomm SM6115 / Snapdragon 662), developed on postmarketOS/Nura with a
mainline Linux 7.2.3 kernel.

> **✅ Tested on real hardware (2026-12-01):** the v0.1 images were flashed to a
> Redmi 9T and booted successfully — display, USB networking and SSH work; touch
> probes but firmware download still fails (see issue below).

![boot console](screenshots/release-v0.1.png)

## Current status (November 2026, tested on real hardware)

| Feature | Status | Notes |
|---|---|---|
| Boot postmarketOS/Nura | ✅ | openrc, UFS, USB CDC-NCM networking + SSH |
| Display | ✅ | NT36672D Xinli v2 panel + PM6125 LPG backlight; panel + `msm` are loaded 20 s after boot to avoid a DSI command-DMA timeout |
| Touch (Novatek NT36672A, SPI) | ✅ | **Working** (2026-12-06): two root causes found — (1) qcom GENI SPI silently drops tx-only transfers, so all writes must be full-duplex (`write_mode=3 page_fd=1`); (2) re-issuing the xdata page select in the IRQ handler corrupts the event stream (`event_skip_page=1`). Coordinates verified against screen corners; see `docs/touch-spi-debug-report.md` |
| WiFi (WCN3990) | 🔧 | Found and fixed missing/incorrect regulator setup for the WLAN rails (L8/L16/L17/L23). QMI WLFW service still does not appear; needs further work |
| Battery indicator | ✅ | `lime_batt.ko` reads PMI632 ADC (`vbat_sns`, USB voltage/current) and exposes a power_supply; UPower/Phosh show percentage + charging state |
| Graphical UI (Phosh) | ✅ | postmarketos-ui-phosh + autologin via greetd; freedreno FD610 hardware acceleration; touch + Wi-Fi + battery integrated |
| About page (Settings) | ✅ | Device model, Snapdragon 662, memory, disk, GPU, kernel; see `docs/ui-battery-about.md` |
| On-screen keyboard | ✅ | phosh-osk-stevia + missing D-Bus service file; web-content workaround via "显示键盘" helper |
| Wi-Fi password prompts | ✅ | nm-applet secret agent (WPA2 networks); WPA3-only hotspots fail (ath10k/WCN3990 SAE limitation) |
| Boot splash | 🟡 | plymouth `pmos-spin` animation runs, but a white simpledrm phase (~15 s) precedes it |
| Display brightness | ⚠️ | PWM duty changes but panel brightness doesn't — real backlight path needs a driver/DTS fix |
| Audio | ❌ | Not started (WCD9375 + SoundWire machine driver port needed) |
| Camera | ❌ | Not started |
| Stock partition backup | ✅ | boot/dtbo/persist/modemst/fsg/vbmeta dumped with sha512 before any flashing |

## Prebuilt images (v0.1)

Flashable test images are published in the
[**v0.1 release**](https://github.com/HJD-Dev365/lime-mainline/releases/tag/v0.1):

- `lime-boot-v0.1.img` — boot image (mainline kernel + DTB)
- `lime-rootfs-v0.1.img.xz` — compressed root filesystem (~0.9 GiB uncompressed)
- `FLASH-GUIDE-v0.1.md` — full instructions (read it first)
- `flash-lime.sh` — helper script

Short version: unlock bootloader, `fastboot erase dtbo`, `fastboot flash boot ...`,
`fastboot flash userdata ...`, reboot. Screen appears after ~20 s; SSH is
`user@172.16.42.1` (password `147147`).

## Repository contents

```
kernel-source/            final kernel sources written for this device
  sm6115-xiaomi-lime.dts     device tree (panel, backlight, USB, touch, WiFi rails)
  panel-xiaomi-lime-nt36672d-xinli.c   NT36672D Xinli panel driver
  touch-driver/              Novatek NT36672A SPI driver (work in progress)
patches/pmaports/         12 pmaports commits (device package, kernel package, configs)
patches/kernel/           kernel patches (DTS, panel drivers, PM6125 LPG backlight)
docs/                     technical reports and status logs
  touch-spi-debug-report.md  the Novatek SPI puzzle, with raw evidence
  touch-port-status.md       touch driver porting notes (~1300 lines)
  status-log.md              running status log
tools/                    helper scripts (boot image builder, touch module build)
debug-tools/              GPIO bit-bang SPI probe + UART pinout images
```

## Reproducing the build

1. Use the Nura pmaports fork (`https://gitlab.nura.eco/nura/pmaports`).
2. Apply `patches/pmaports/*.patch` on top of `main` (`git am`), or just fetch the
   branch referenced in the commit messages.
3. Build a device image with pmbootstrap (cross-native, no aarch64 emulation needed):
   ```
   pmbootstrap init   # device: xiaomi-lime
   pmbootstrap build linux-nura-qcom-sm61x5
   pmbootstrap build device-xiaomi-lime
   pmbootstrap install
   ```
4. Flash: `fastboot erase dtbo` is **mandatory** (the mainline DTB has no
   `__symbols__`, so ABL's overlay aborts and the device returns to fastboot after
   ~5 s), then flash `boot` and the rootfs to `userdata`.

## The one unsolved problem: Novatek NT36672A host-download firmware

The touch controller identifies itself correctly and the driver registers an input
device, but the on-chip firmware download fails. Summary of what was established
(full details and hex dumps in `docs/touch-spi-debug-report.md`):

- Trim/ID read at `0x1F64E` works reliably: `0a 00 00 72 66 03`.
- All other xdata accesses (SRAM, registers, event page) are unreliable: they return
  `0xFF` on a fresh boot and non-repeatable "sliding window" data after any write.
- Register write/read pairs never read back the written value.
- A software GPIO bit-bang SPI master (see `debug-tools/bitbang-probe`) reproduces the
  trim ID with the exact same framing, and shows the *same* failure pattern as the
  GENI controller — so the Linux SPI controller is **not** the problem.
- Bus pinout confirmed: SCLK=GPIO71, MOSI=GPIO7, MISO=GPIO6, CS0=GPIO80.
- Vendor-style init (ENG_RST, reset release, SWRST_N8=0x69, SPI_RD_FAST=0) does not
  change behaviour.

We would very much appreciate any hints about the bootloader/download handshake of
host-download NT36672A parts, or a logic-analyser capture of the stock Android kernel
talking to this IC during its firmware download.

## Credits

- Device wiki, UART pinout and firmware packaging: **Heit0r**
  (https://wiki.nura.eco/wiki/Xiaomi_Redmi_9T_(xiaomi-lime))
- Novatek nt36xxx mainline driver: **George Chan / 99degree**
  (https://github.com/99degree/linux/tree/nt36xxx)
- Vendor reference sources: Xiaomi `lime-q-oss` kernel
  (https://github.com/MiCode/Xiaomi_Kernel_OpenSource/tree/lime-q-oss)
- Everything else in this repository was written/collected during this port.

## License

Kernel sources and patches are GPL-2.0 (or the license of the file they modify).
Proprietary firmware blobs (e.g. the touch firmware from the stock vendor
partition) are **not** included in this repository.
