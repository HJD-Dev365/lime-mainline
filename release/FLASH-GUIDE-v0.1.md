# Xiaomi Redmi 9T / Note 9 4G (lime) — prebuilt image v0.1

These are **test images** for people who just want to try the port without building
anything. Read everything before flashing.

## What works in v0.1

- Boots postmarketOS/Nura (openrc, mainline Linux 7.2.3)
- Screen works (appears ~20 s after boot — this is intentional; the panel and `msm`
  are loaded late to avoid a DSI command-DMA timeout)
- USB networking + SSH (`ssh user@172.16.42.1`, password `147147`)
- Touch: **NOT working yet** (driver probes, input device registers, but the touch
  firmware download fails — see project README)

## Requirements

- Xiaomi Redmi 9T / Redmi Note 9 4G (`lime`, SM6115); 4/6 GB variants should both work
- **Unlocked bootloader** (fastboot)
- A Linux/macOS/Windows PC with `fastboot`
- **Your own stock firmware backup** — flashing this wipes `boot` and `userdata`
  (all Android data). The bootloader is not touched.

## Flash

```bash
# 1) decompress the rootfs image (about 914 MiB, needs ~1 GB free)
unxz lime-rootfs-v0.1.img.xz

# 2) IMPORTANT: dtbo must be empty for the mainline DTB to be used
fastboot erase dtbo

# 3) boot image + root filesystem (rootfs goes to the "userdata" partition)
fastboot flash boot lime-boot-v0.1.img
fastboot flash userdata lime-rootfs-v0.1.img

# 4) reboot
fastboot reboot
```

Or use the helper script: `./flash-lime.sh`

## First boot

- The screen stays black for ~20 s, then the panel initialises.
- SSH over USB: the phone runs a CDC-NCM gadget, IP `172.16.42.1`
  (user `user`, password `147147`).
  ```bash
  ssh user@172.16.42.1
  ```
- To get a desktop you will need to configure the device further; v0.1 is a
  console/SSH image.

## Known limitations

- Touchscreen firmware download not solved yet.
- WiFi (WCN3990) not working yet.
- Battery/charging UI, audio, camera not implemented.
- This is a *testing* image. Do not flash it on a device you depend on.

## Restoring Android

Flash your own stock `boot.img` / `userdata.img` (or a full fastboot ROM).
`fastboot erase dtbo` can stay — Android does not need it.
