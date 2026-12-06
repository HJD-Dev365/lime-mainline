# lime-tools

Small host-side utilities for the Xiaomi Redmi 9T / Redmi Note 9 4G (`lime`, SM6115)
mainline Linux port.

## lime-flash.sh

Flash the prebuilt release images (or your own `lime-boot.img` / `lime-rootfs.img`):

```sh
./lime-flash.sh                       # uses ./lime-boot.img + ./lime-rootfs.img[.xz]
./lime-flash.sh my-boot.img my-root.img
```

It checks for a fastboot device, warns about data loss, erases `dtbo` (required for
the mainline DTB), flashes `boot` + `userdata` and reboots.

## lime-uart-log.sh

Capture the phone's debug UART through a USB-TTL adapter (115200 8N1):

```sh
./lime-uart-log.sh 60 uart.log
```

UART test pads are marked **T** (TX) and **R** (RX) on the mainboard; connect
`T -> adapter RX`, `GND -> GND`. The pads are 1.8 V.

## lime-backup.sh

Back up the critical partitions (`boot dtbo persist persistbak modemst1 modemst2
fsg fsgall vbmeta`) over SSH from a running Linux on the phone:

```sh
LIME_SUDO_PASS=147147 ./lime-backup.sh 172.16.42.1 user my-backup
```

The images are copied to the host and a `SHA256SUMS` file is written.

## Safety

- Never flash/write `persist`, `modemst*`, `fsg` unless you have a backup
  (IMEI/baseband data lives there).
- `dtbo` must stay erased for mainline.
- Nothing here touches the bootloader.
