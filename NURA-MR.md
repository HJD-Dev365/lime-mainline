## Add Xiaomi Redmi 9T / Redmi Note 9 4G (lime, SM6115) device support

### What this MR contains (12 commits)

- `device-xiaomi-lime`: new device package (cross-native build, header v2 boot,
  deviceinfo, display blacklist + delayed bring-up services, touch firmware and
  modprobe configuration).
- `linux-nura-qcom-sm61x5`: kernel patches
  - `0001` lime device tree (panel, PM6125 LPG backlight, USB, touch node + SPI pinctrl, WiFi rails)
  - `0002` NT36672D Xinli panel driver
  - `0003` PM6125 LPG backlight support
  - config: `DRM_MSM` built-in (without OCMEM/AOSS_QMP) so the panel is initialised early,
    plus the touch driver module.
- `device-xiaomi-lime`: display bring-up workaround (blacklist display modules and load
  panel + `msm` 20 s after boot) — avoids a DSI command-DMA timeout (-110) seen in testing.

### Tested

- Boots on real hardware, screen works, USB networking + SSH work, display stable over
  long runs.

### Known issues

- Touch firmware download for the host-download NT36672A variant is not finished
  (driver probes, input device registers; downloads fail — see
  `patches/` notes in the repository/LINK).
- WiFi: WCN3990 QMI WLFW service does not appear yet.
- Battery/charging, audio, camera not implemented.

### How to test

```
pmbootstrap init   # xiaomi-lime
pmbootstrap install
fastboot erase dtbo   # required
pmbootstrap flasher flash_kernel
pmbootstrap flasher flash_rootfs --partition userdata
```
