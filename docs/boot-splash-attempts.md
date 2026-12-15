# 开机动画（boot splash）实验记录 — 2026-12-15

## 现状

- 默认 boot 镜像 `pmos-boot-gpu-fix.img`：`CONFIG_DRM_MSM=m`，msm 由
  `/etc/local.d/display.start` 延迟 ~20 s 加载；cmdline 没有 `splash` → **没有开机动画**
  （DTS 里 `framebuffer0` simple-framebuffer 已 `status = "disabled"`）。
- 2026-12-15 试验（**成功了动画，但 USB 挂了**）：
  - 内核 config 改 `DRM_MSM=y`（并把 DRM_EXEC/DRM_GPUVM/DRM_SCHED/DRM_DISPLAY_HELPER/
    DRM_DISPLAY_DP_AUX_BUS/QCOM_MDT_LOADER/QCOM_UBWC_CONFIG 改 y，
    `QCOM_OCMEM` / `QCOM_AOSS_QMP` 关掉，同 11-22 的 build-test 内核）；
  - initramfs 加 GPU 固件（`qcom/a630_sqe.fw` + `a610_zap.*`）、背光模块
    （`leds-lm3692x` + `led_bl`，面板 probe 需要 backlight 设备），新模块元数据；
    并在 `init_2nd.sh` 的 `setup_udev` 后 modprobe 背光；
  - cmdline 加 `quiet splash plymouth.ignore-serial-consoles plymouth.prefer-fbcon clk_ignore_unused`。
  - 结果：**boot 动画出来了（约 2–4 秒就显示 Plymouth spin）**，之后也能进 Phosh 桌面；
    **但 USB gadget 没有起来**：
    - `/sys/class/udc/4e00000.usb` 存在，但 `state` = **not attached**
    - `/sys/kernel/config` 不存在（configfs 没挂载）
    - `dmesg` 里没有 `Setting up USB gadget through configfs`
    - → 无 USB 网络/SSH，Windows 也枚举不到设备。
  - 因此该配置**不能作为默认镜像**（失去 USB/SSH 通路，恢复要按键进 fastboot）。
    需要先找出「builtin DRM 配置下 USB gadget 为什么没建起来」再继续。

## 对照日志

v3（builtin DRM，失败 boot，via 手机终端）：

```
[2.839829] [pmOS-rd]:   ❬❬ PMOS STAGE 2 ❭❭
[4.399226] [pmOS-rd]: Setting framebuffer mode to: U:1080x2340p-0
[6.930877] [pmOS-rd]: couldn't open /dev/input/: No such file or directory
[7.944159] [pmOS-rd]: Trying to mount subpartitions for 8 seconds...
[13.516714] [pmOS-rd]: Unable to resize root partition: failed to find qualifying partition
...
[14.873729] [pmOS-rd]: Switching root
```

正常的 boot（DRM=m，via ssh dmesg）：

```
[5.402364] [pmOS-rd]:   ❬❬ PMOS STAGE 1 ❭❭
[5.412708] [pmOS-rd]:   ❬❬ PMOS STAGE 2 ❭❭
[6.912524] [pmOS-rd]:   Setting up USB gadget through configfs
[6.986368] configfs-gadget.g1 gadget.0: HOST MAC 2a:02:c0:a0:c6:c8
[7.051901] [pmOS-rd]: Trying to start server ... interface: usb0
...
state = configured; /proc/mounts: configfs /sys/kernel/config configfs ...
```

**差异**：正常 boot 的 `Setting up USB gadget through configfs`（`setup_usb_network_configfs`
里的 echo）在 v3 里没有出现。该函数在此之前有两个提前 return 的条件，都是 `info()`：

```
if ! [ -e "$CONFIGFS" ]; then      # CONFIGFS=/sys/kernel/config/usb_gadget
    info "usb_gadget not found in configfs, skipping gadget setup..."; return
if [ -z "$(get_usb_udc)" ]; then
    info "No UDC found, skipping gadget setup..."; return
```

## 下一步

1. 下一次试验在 cmdline 加 **`rd.info`** → `info()` 日志进 dmesg → 直接看是
   "usb_gadget not found in configfs" 还是 "No UDC found"。
2. 试验方式要安全，不能再占 boot 分区：试 `fastboot boot <image>`（ABL 可能不支持）或
   **kexec**（`kexec -l` + `kexec -e`，需 CONFIG_KEXEC=y 与 kexec-tools）——失败直接断电重启
   仍回到原 boot。
3. 可疑点：builtin DRM 时 msm 在 ~2 s 就 probe（显示早期时序变了）；
   `QCOM_OCMEM`/`QCOM_AOSS_QMP` 关掉后时钟/供电域 sync_state 对 dwc3/UDC 的影响；
   `mount -t configfs` 的挂载点 /sys/kernel/config 是否在该时序下存在。
4. 亮度下限保护（`brightness-guard` + lime-query clamp 1..255）与
   lime 小助手（special-edition）升级已在 2026-12-15 完成并装到手机。

## 相关文件（本机 D:\projects\dsh\lime-port\，均不在 git 里）

- `pmos-boot-builtin-bl.img` — builtin DRM + backlight initramfs（动画 OK、USB 挂）的最后一次
- `pmos-boot-gpu-fix.img` — 要刷回的默认正常镜像
- `D:\tools\Image-builtin` — builtin DRM 的 Image
- `D:\tools\initramfs-v3.zst` — initramfs (firmware + backlight modules + modprobe patch)
