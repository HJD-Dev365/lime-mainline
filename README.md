# Xiaomi Redmi 9T / Redmi Note 9 4G (`lime`) — mainline Linux / postmarketOS port

[![device](https://img.shields.io/badge/device-Xiaomi%20lime%20(SM6115)-green)](https://github.com/HJD-Dev365/lime-mainline)
[![kernel](https://img.shields.io/badge/kernel-mainline%207.2.x-blue)](https://github.com/HJD-Dev365/lime-mainline)
[![distro](https://img.shields.io/badge/distro-postmarketOS%20(Nura%20edge)-purple)](https://postmarketos.org)
[![status](https://img.shields.io/badge/status-touch%20%2B%20Phosh%20%2B%20battery%20working-brightgreen)](https://github.com/HJD-Dev365/lime-mainline/releases)

A working-in-progress **mainline Linux** port for the Xiaomi Redmi 9T / Redmi
Note 9 4G (`lime`, Qualcomm **SM6115 / Snapdragon 662**), running
**postmarketOS (Nura edge)** with a mainline kernel. Touchscreen, display,
Wi-Fi (WPA2), the Phosh desktop, battery reporting and a complete "About" page
already work on real hardware.

<p align="center">
  <img src="screenshots/settings-about.png" width="240" alt="About page">
  <img src="screenshots/settings-wifi.png" width="240" alt="Wi-Fi settings">
  <img src="screenshots/phosh-apps.png" width="240" alt="Phosh desktop">
</p>

## Current status (December 2026, tested on hardware)

| Feature | Status | Notes |
|---|---|---|
| Boot postmarketOS / Nura | ✅ | openrc, UFS, USB CDC-NCM networking + SSH (`user@172.16.42.1`, password `147147`) |
| Display | ✅ | NT36672D Xinli v2 panel + PM6125 LPG backlight; panel/msm are loaded ~20 s after boot to avoid a DSI command-DMA timeout |
| **Touchscreen** (Novatek NT36672A, SPI) | ✅ | Two root causes found and fixed: GENI SPI silently drops tx-only transfers (all writes are full-duplex), and re-selecting the xdata page inside the IRQ handler corrupts the event stream. Coordinates verified on all corners |
| GPU / hardware acceleration | ✅ | freedreno **FD610** (Adreno 610) on GLES2 (Mesa 26.3.2). The former `adreno_idle timeout … gpu hw init failed -22` was caused by an overclock leftover in `sm6115.dtsi` (`opp-980000000` `opp-supported-hw` 0x7 → 0x3; this unit is a speed-bin-2 GPU capped at 950 MHz) — see [docs/gpu-status.md](docs/gpu-status.md). `run-phosh.sh` still falls back to pixman automatically if GPU init ever fails |
| **Phosh graphical desktop** | ✅ | autologin via greetd; compositor forced onto the msm DRM card (simpledrm disappears on hand-off) |
| On-screen keyboard | ✅ | `phosh-osk-stevia` + missing D-Bus service file supplied; web-content workaround via "显示键盘" helper |
| Wi-Fi (WCN3990) | 🟡 | WPA2 networks work (school/campus captive portals work through Epiphany); WPA3-only hotspots are rejected by the ath10k/WCN3990 firmware (SAE). Firmware reports no MAC, so we now inject a stable locally-administered address from the DT (`02:58:2c:9b:12:21`) — see [docs/wifi-mac.md](docs/wifi-mac.md) |
| Wi-Fi password dialogs | ✅ | `nm-applet` provides the NetworkManager secret agent Phosh lacks |
| **Bluetooth** (WCN3990) | ✅ | QCA wcn399x over GENI UART3 (`hci_uart`/`btqca`, auto-loads at boot). Runs on ROM firmware: auto-selected `qca/crbtfw12.tlv` is missing, driver falls back to ROM fw; the factory firmware in the `bluetooth` partition is rejected by this ROM's download protocol. Scanning works (50 devices/12 s). BD address is still the controller default `00:00:00:00:5A:AD` — see [docs/bluetooth-status.md](docs/bluetooth-status.md) |
| **Battery indicator** | ✅ | `lime_batt.ko` reads the PMI632 ADC (`vbat_sns`, USB voltage/current) and exposes a standard `power_supply`; UPower/Phosh show percentage and charging state |
| **About page** (Settings → About) | ✅ | device model, Snapdragon 662 ×8, memory, disk, GPU, kernel, OS — see [docs/ui-battery-about.md](docs/ui-battery-about.md) |
| **Display brightness** | ✅ | TI **LM36923** LED driver on I2C1 (`0x36`, GPIO99 enable): `/sys/class/backlight/backlight` 0–255, works on hardware — see [patches/backlight-wip](patches/backlight-wip) |
| Boot splash | 🟡 | early Plymouth animation works with a `DRM_MSM=y` (builtin) kernel (screen lights ~2 s), but that config breaks the initramfs USB gadget (UDC stays `not attached`, no USB net/SSH); default image keeps DRM=m late-load (no animation) — see [docs/boot-splash-attempts.md](docs/boot-splash-attempts.md) |
| Audio | 🟡 | WCD9375 codec + SoundWire + machine card probe and DSP ASM commands work; DSP does not consume pcm data yet (see [patches/audio-wip](patches/audio-wip)) |
| Camera | 🟡 | CAMSS pipeline probes (`/dev/media0`, video0-7); sensor drivers (S5KGM2 / OV8856) still missing |
| Sensors / compass / modem | ❌ | magnetometer lives in Qualcomm SSC (no mainline driver); telephony not started |
| Stock partition backup | ✅ | boot/dtbo/persist/modemst/fsg/vbmeta dumped with sha512 before flashing |

## 日常应用（普通版预装）

通用版建议预装的常用应用（脚本：[presets/apps-common.sh](presets/apps-common.sh)）：

| 应用 | 包 | 状态 |
|---|---|---|
| 日历 | `gnome-calendar` | ✅ 可用 |
| 天气 | `gnome-weather` | ✅ 可用（需联网） |
| 录音机 | `gnome-sound-recorder` | 🟡 应用可用，麦克风受 DSP 数据流问题限制 |
| 相机 | `megapixels` | 🟡 已预装，传感器驱动待完成 |
| 浏览器 | `firefox` | ✅ aarch64 原生；Edge/Via 为 Android 应用，无 Linux aarch64 版本 |
| 指南针 | — | ❌ 磁力计在 Qualcomm SSC（ADSP）中，主线无驱动，无法实现 |

```sh
sudo sh presets/apps-common.sh
```

## Download & flash (v0.2)

Flashable images are published in the
[**v0.2 release**](https://github.com/HJD-Dev365/lime-mainline/releases/tag/v0.2):

| Asset | Description |
|---|---|
| `lime-boot-v0.1.img` | boot image (mainline kernel + DTB, display fixes) |
| `lime-boot-v0.1-splash.img` | same boot image with the plymouth boot animation enabled |
| `lime-rootfs-v0.3-touch.img.xz` (\*.part00..10 if split) | postmarketOS root filesystem (console + working touch) — see [REASSEMBLE-v0.2.md](release/REASSEMBLE-v0.2.md) if split |
| `device-files.tar.gz` | configs/scripts/module that add Phosh, battery, About page and Wi-Fi dialogs on top of the rootfs |
| `FLASH-GUIDE-v0.2.md` / `CHANGELOG-v0.2.md` / `SHA256SUMS-v0.2.txt` | instructions, release notes, checksums |

Short version (unlocked bootloader, `fastboot` available):

```bash
xz -dk lime-rootfs-v0.3-touch.img.xz
fastboot erase dtbo
fastboot flash boot lime-boot-v0.1.img
fastboot flash userdata lime-rootfs-v0.3-touch.img
fastboot reboot
```

First boot: screen lights up after ~20 s, SSH becomes available after ~40 s.
To turn the console image into the graphical system, copy `device-files.tar.gz`
to the device and run:

```sh
tar xzf device-files.tar.gz
cd device-files
./install-phosh.sh        # graphical stack (~1.5 GiB, needs internet)
./apply-device-files.sh   # configs, battery module, services
reboot
```

See [FLASH-GUIDE-v0.2.md](release/FLASH-GUIDE-v0.2.md) for details and
[device-files/README.md](device-files/README.md) for what each file does.
If you re-flash from scratch and end up with a black screen / no Phosh, see
[docs/reflash-recovery.md](docs/reflash-recovery.md) for the exact recovery
steps (backlight modules, dbus fix, greetd boot ordering, resize2fs, ...).

## What was the hard part?

Both major blockers were non-obvious hardware/protocol issues, documented in
[docs/touch-spi-debug-report.md](docs/touch-spi-debug-report.md):

1. **GENI SPI silently drops tx-only transfers on this SoC.** Every vendor-style
   write (page select, SWRST, firmware SRAM) had no effect, while reads worked —
   so the touch firmware download always failed and register/event data looked
   random. Fix: perform **all writes as full-duplex transfers**.
2. **Re-selecting the xdata page in the touch IRQ handler corrupts the event
   stream** (x/y stuck at 175). Fix: read the event buffer without a per-IRQ page
   select, exactly like the vendor driver.

The display/UI stack has its own ordering pitfalls (all documented in
[docs/ui-battery-about.md](docs/ui-battery-about.md)): msm must load late to
avoid a DSI command DMA timeout, the compositor must not start on the
bootloader's `simpledrm` device, and greetd must not wait for the display inside
`start_pre` because `/etc/local.d` runs with `after *` (that deadlocks boot).

## Repository layout

```
kernel-source/
  touch-driver/        ported Novatek NT36672A SPI driver (touchscreen)
  lime-batt/           battery gauge module (PMI632 ADC -> power_supply)
device-files/          device configs + install scripts (Phosh, battery, About)
tools/                 build/repack/flash helpers (kernel modules, boot.img)
patches/               kernel patches
docs/                  technical write-ups (touch SPI debug, UI/battery/About)
release/               flash guides, changelogs, checksum lists
screenshots/           screenshots from real hardware
lime-tools/            convenience scripts (flash, backup, UART log)
```

## Building the kernel modules

The kernel is built by pmbootstrap (`linux-nura-qcom-sm61x5` 7.2.3). The
out-of-tree modules need the kernel config from the package:

```bash
./tools/build-touch-module.sh v22   # Novatek touch driver (.ko)
./tools/build-batt-module.sh v2     # lime battery gauge (.ko)
```

Both produce `.ko` files with vermagic `7.2.3-sm61x5 SMP preempt mod_unload
aarch64` (the scripts temporarily hide the git dir to avoid a `+` suffix).

## Boot image repacking

`tools/make-pmos-bootimg.sh` and `tools/make-bootimg-from-image.sh` re-pack a
pmOS boot image (header v2, uncompressed Image, separate DTB) without touching
the rootfs. The splash variant only adds `splash` to the kernel cmdline.

## Known issues / roadmap

- **Display brightness**: PWM output changes but the panel does not; find the
  real backlight control path (PMI632 WLED or DSI command) and fix it.
- **WPA3-only Wi-Fi**: SAE handshake rejected by WCN3990 firmware; use WPA2
  networks/hotspots for now.
- **Audio**: WCD9375 codec + SoundWire + SM6115 machine driver port.
- **Boot splash**: early Plymouth animation needs `DRM_MSM=y` builtin; that config
  currently breaks the initramfs USB gadget (UDC `not attached`), so it is not in
  the default image yet — see [docs/boot-splash-attempts.md](docs/boot-splash-attempts.md).
- **Camera / sensors / modem / telephony**: not started.
- Upstreaming the Novatek driver and the battery module.

## Credits

- [postmarketOS](https://postmarketos.org) / [Nura](https://nura.eco) for the
  distro and kernel packaging
- [99degree/linux issue thread](https://github.com/99degree/linux/issues/15) for
  the mainline bring-up discussion
- The vendor NT36672A driver from the Xiaomi `lime-q-oss` kernel, used as
  protocol reference

## License

GPL-2.0 (kernel drivers), MIT (scripts and docs) — see [LICENSE](LICENSE).

---

## 中文简介

小米 Redmi 9T / Redmi Note 9 4G（`lime`，SM6115/骁龙662）的 **Linux 主线 +
postmarketOS** 移植。当前已可用：显示、**触摸（已修复两个根因）**、Phosh 图形桌面
（freedreno 硬件加速）、屏幕键盘、Wi-Fi（WPA2/校园门户）、**电量显示**、
完整的「关于本机」页面、开机动画（部分）。已知问题：屏幕亮度调节、WPA3 热点、
音频/相机未开始。刷机镜像与使用说明见 [v0.2 release](https://github.com/HJD-Dev365/lime-mainline/releases/tag/v0.2)。
