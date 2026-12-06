# lime mainline test images v0.2 (touch working)

Images (this release):
- `lime-boot-v0.1.img` — boot image (mainline kernel 7.2.3 + DTB, display fixes)
- `lime-rootfs-v0.3-touch.img.xz` — root filesystem **with working touch**
  (Novatek NT36672A: full-duplex SPI writes + vendor-style event reads)

## If a big file is split

The rootfs (and possibly the splash boot image) may be published as 20 MB
parts because the upload link stalls on single large files. Reassemble with:

```bash
cat lime-rootfs-v0.3-touch.img.xz.part* > lime-rootfs-v0.3-touch.img.xz
```

See [REASSEMBLE-v0.2.md](REASSEMBLE-v0.2.md) for checksums and details.

## Requirements
- Unlocked bootloader
- `fastboot` / `adb` on the host
- The `dtbo` partition must stay erased (mainline boots from the DTB in the boot image)

## Flash
```bash
# 1. uncompress rootfs
xz -dk lime-rootfs-v0.3-touch.img.xz

# 2. bootloader mode
adb reboot bootloader        # or: power off, hold vol-down + power

# 3. flash (NOTE: userdata is overwritten!)
fastboot erase dtbo
fastboot flash boot lime-boot-v0.1.img
fastboot flash userdata lime-rootfs-v0.3-touch.img
fastboot reboot
```

## First boot
- Screen lights up after ~20 s (display is loaded late on purpose)
- USB networking: phone `172.16.42.1`, host `172.16.42.2`
- SSH: `ssh user@172.16.42.1` (password `147147`)
- **Touch** loads automatically at boot (`/etc/local.d/touch.start`, ~60 s after boot)
  - test: `sudo dmesg | grep "event decoded"`
  - the VT console blanking is disabled by `/etc/local.d/display.start`
    (a blanked panel disables the panel-follower touch IRQ)

## Recovery
- Back up your stock partitions first (`boot`, `dtbo`, `persist`, `modemst*`, `fsg`)
- To return to Android: `fastboot flash boot <stock boot.img>`,
  `fastboot flash dtbo <stock dtbo.img>`, restore `userdata`

## Known limitations
- WiFi: ath10k_snoc loads but QMI WLFW service doesn't come up yet
- Battery/charging and audio not started
- IR camera not supported
