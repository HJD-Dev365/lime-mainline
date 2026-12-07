# Mainline Linux 7.4-rc6 build for Xiaomi lime (SM6115)

**Status: BOOTS on the device.** First successful mainline boot: 2026-12-07.

## Recipe

1. Fetch vanilla mainline (tested: `torvalds/linux` master tarball, `VERSION=7
   PATCHLEVEL=4 SUBLEVEL=0 EXTRAVERSION=-rc6`).
2. Apply the four pmaports kernel patches kept in this directory
   (order matters: panel, leds-lpg-pm6125, novatek touch, lime DTS/pm6125/YAML).
   Note the qcom `Makefile` hunk for the DTB entry may need manual
   re-adding (`dtb-$(CONFIG_ARCH_QCOM) += sm6115-xiaomi-lime.dtb`).
3. Replace `arch/arm64/boot/dts/qcom/sm6115-xiaomi-lime.dts` with the current
   full port DTS (audio/CAMSS/BT/display included — see the `audio-wip`,
   `camera-wip`, `bt-wip` directories of this repo).
4. Config: start from the device's shipped kernel config
   (`/proc/config.gz` of the pmOS 7.2.3 kernel), then `olddefconfig` for 7.4
   and re-enable:
   - `CONFIG_DRM_PANEL_XIAOMI_LIME_FT8719_TRULY=m`
   - `CONFIG_DRM_PANEL_XIAOMI_LIME_NT36672A_TIANMA=m`
   - `CONFIG_DRM_PANEL_XIAOMI_LIME_NT36672D_XINLI=y`
   - `CONFIG_TOUCHSCREEN_NOVATEK_NT36XXX_SPI=m`
   `chosen` bootloader cmdline still selects
   `msm_drm.dsi_display0=qcom,mdss_dsi_nt36672d_xinli_v2_video`.
5. Build: `make O=out ARCH=arm64 LLVM=1 -j$(nproc) Image modules`
   (LLVM/clang works; Image ~29.9 MB).
6. Modules: install all 785 `.ko` into the phone's
   `/lib/modules/7.4.0-rc6-sm61x5/`, run
   `depmod -a 7.4.0-rc6-sm61x5`.
7. **Initramfs must be rebuilt with 7.4 modules too** — otherwise the pmOS
   initramfs only has 7.2.3 modules, the USB NCM gadget never comes up
   and the device looks "hung" (this was the cause of the earlier failed
   test). Add the same module list the shipped initramfs contains
   (evdev, u_ether, u_serial, usb_f_acm/ncm/rndis/mass_storage,
   libcomposite, uas, usb-storage, btrfs, f2fs, xfs) under
   `/lib/modules/7.4.0-rc6-sm61x5/` and regenerate modules.dep.
8. Pack with mkbootimg (same offsets as before, header v2, 4K pages).
   Mainline boot image: `pmos-boot-mainline-7.4-irfs.img` (56 MB, host).

## Verified working on mainline 7.4

- Kernel boots, root ext4 mounts, USB NCM networking up (SSH over USB).
- DRM/MSM + DSI bound, `fb0` msmdrmfb created (`card0-DSI-1: connected`).
- CAMSS camera pipeline probes again: `/dev/media0`, `video0...`.
- WCN3990 Bluetooth hci0 probes and downloads firmware/NVM (same HCI
  reset timeout as on the 7.2.3 kernel).
- Audio still blocked by the DSP data-flow issue (see `audio-wip`).

## Known gaps on mainline

- Panel driver uses the bootloader cmdline panel selection, works.
- Touch driver (`TOUCHSCREEN_NOVATEK_NT36XXX_SPI`) needs enabling; module was
  not built in this first pass.
- Scheduler: schedutil + OPPs work (from the 7.2.3 config).
