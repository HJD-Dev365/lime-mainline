# Reassembling split release assets (v0.2)

The uplink used to publish v0.2 kept stalling on single large files, so the
root filesystem is published as **5 MB parts**:

```
lime-rootfs-v0.3-touch.img.xz.part00 .. part41  -> lime-rootfs-v0.3-touch.img.xz
lime-boot-v0.1-splash.img                       (whole, 40 MB)
lime-boot-v0.1.img                              (whole, 40 MB)
```

Reassemble (download all parts into one directory):

```bash
cat lime-rootfs-v0.3-touch.img.xz.part* > lime-rootfs-v0.3-touch.img.xz   # parts are already in order
xz -t lime-rootfs-v0.3-touch.img.xz
sha256sum lime-rootfs-v0.3-touch.img.xz
# must print b09fdc7c3e08a1cadf19e2de5f72dd4bbcd8cca773dce1576c62fdee5c3d3a0e
```

For the boot image:

```bash
cat lime-boot-v0.1-splash.img.part* > lime-boot-v0.1-splash.img   # only if split
sha256sum lime-boot-v0.1-splash.img
# must print 71d896353c9ccf8a1aa052f3f2a74ce819967e55daf057b9aa7f876f3e1bef7e
```

Then continue with `FLASH-GUIDE-v0.2.md` as usual.
