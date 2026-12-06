# Reassembling split release assets (v0.2)

The campus upload link used to publish v0.2 stalls on single large files, so
the biggest images are also provided as 20 MB parts. The complete files are:

```
lime-rootfs-v0.3-touch.img.xz.part00 .. part10   -> lime-rootfs-v0.3-touch.img.xz
lime-boot-v0.1-splash.img                        (or .part00/.part01 if split)
```

Reassemble (download all parts into one directory):

```bash
cat lime-rootfs-v0.3-touch.img.xz.part* > lime-rootfs-v0.3-touch.img.xz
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
