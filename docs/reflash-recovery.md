# 重新刷机后恢复图形界面 / 触摸 / 背光（2026-12-14 实测）

如果 `userdata` 被清空、需要重新刷机，刷完 `lime-boot` + `lime-rootfs-v0.3-touch.img`
之后只能得到**控制台 + 触摸**的基础系统（黑屏、无 Phosh）。按下面步骤可以恢复到
完整可用的桌面状态。以下全部在手机上（root）或通过 SSH 执行。

## 0. 刷机与首次启动

```bash
fastboot erase dtbo
fastboot flash boot  pmos-boot-gpu-fix.img            # 最新 boot（背光/蓝牙/WiFi MAC/GPU OPP 修复）
fastboot flash userdata lime-rootfs-v0.3-touch.img
fastboot reboot
```

> ⚠️ 不要用 12-08 的 `pmos-boot-wifi-mac.img` / `pmos-boot-bt-final.img` 等旧 boot：
> 它们的 DTB 里还带着 GPU 超频改动（`opp-980000000` `opp-supported-hw=<0x7>`），
> 会让 GPU 初始化失败、只能软件渲染（卡顿）。详见 [gpu-status.md](gpu-status.md)。

首次启动后：
- USB 网卡 `usb0`，主机 `172.16.42.2`、手机 `172.16.42.1`
- `ssh user@172.16.42.1`（密码 `147147`）
- 根文件系统只有约 867 MB，先扩容：
  ```sh
  sudo resize2fs /dev/sda11     # 变成 103.7G
  ```

## 1. 安装 Phosh 图形栈（需要手机联网）

```sh
sudo apk update
sudo apk add postmarketos-ui-phosh epiphany network-manager-applet gnome-console
```

> 如果暂时没有 WiFi，可以让手机经主机代理联网（纯应用层，不改主机网络）：
> 主机开一个代理端口（如 Clash 7897），手机在 `/etc/apk/repositories` 临时换成
> `http://mirrors.ustc.edu.cn/postmarketos/main` + `http://mirrors.ustc.edu.cn/alpine/edge/{main,community,testing}`，
> 然后 `http_proxy=http://<主机IP>:7897 https_proxy=... apk add ...`。
> 装完把 `/etc/apk/repositories.orig` 还原。

## 2. 修复 dbus 版本不一致（否则 Phosh 起不来）

安装 Phosh 时 `dbus` 会升级到 1.16.6，但 `dbus-libs` 可能还停在 1.16.4，导致：

```
Error relocating /usr/sbin/dbus-daemon: _dbus_message_get_reply_serial_if_reply: symbol not found
```

修复：

```sh
sudo apk upgrade dbus dbus-libs
dbus-daemon --version     # 确认能运行
```

## 3. 补回背光模块（否则 panel 探测失败、没有 DRM 卡 → 黑屏）

`lime-xiaomi-nt36672d-xinli` 面板驱动的 probe 里有
`drm_panel_of_backlight()`，**背光设备不存在时 panel 不会 attach，DRM 卡就不会创建**。
内核配置里 `leds-lm3692x`、`led_bl` 都是 `=m`，而 v0.3 rootfs 里没带这两个模块。

仓库 `device-files/modules/` 已带上 `leds-lm3692x.ko` + `led_bl.ko`（重新打包的 `device-files.tar.gz` 同样包含），
`apply-device-files.sh` 会自动安装到 `/lib/modules/$(uname -r)/kernel/drivers/...`
并 `depmod`。装完重启后确认：

```sh
ls /sys/class/drm/                 # 应有 card0、card0-DSI-1
cat /sys/class/backlight/backlight/brightness   # 默认 190
```

## 4. 应用 device-files（桌面脚本、电量模块、About 页、服务）

```sh
sudo sh apply-device-files.sh
```

## 5. 修复 greetd 开机自启（dbus 依赖 + 时序）

两个坑：

1. `greetd` 的 init 脚本原来只有 `need localmount` / `need elogind`，开机时
   **比 dbus 先启动**，PAM 报 `pam_elogind: Failed to connect to system bus`，
   会话失败、greetd 崩溃、Phosh 不出现。→ 已在 `device-files/etc/init.d/greetd`
   补上 `need dbus`。
2. 开机时序仍可能让 greetd 在 DRM 卡出现之前就结束会话。→ 新增
   `device-files/etc/local.d/zz-phosh.start`：等 `card0-DSI-1` 状态变成
   `connected` 后再 `rc-service greetd start`（在 `display.start` 之后执行）。

装好后确认：

```sh
ps aux | grep -E "greetd|phoc|phosh"     # 应有 greetd、phoc、gnome-session、phosh
cat /sys/class/drm/card0-DSI-1/status    # connected
cat /proc/bus/input/devices | grep -A2 nt36xxx   # 触摸设备 nt36xxx_spi_0
```

## 6. 其他（WiFi MAC / 蓝牙）

`pmos-boot-wifi-mac.img` 的 DTB 已包含 WiFi 固定 MAC、蓝牙节点和背光节点；
rootfs 还需要配套模块（`ath10k_core.ko`/`ath10k_snoc.ko` 带 DT MAC 支持、
`hci_uart.ko`）。这些模块在 `lime-port/build-run/source/` 下，可用
`scp` 推到 `/lib/modules/7.2.3-sm61x5/kernel/drivers/...` 后 `depmod -a`。

## 故障排查速查

| 现象 | 原因 | 解决 |
|---|---|---|
| 黑屏、`/sys/class/drm/` 为空 | 背光模块缺失 → panel probe 失败 | 安装 `leds-lm3692x.ko` + `led_bl.ko`，`depmod`，重启 |
| 黑屏、有 card0 但无 Phosh | Phosh 未装 / greetd 未起 | `apk add postmarketos-ui-phosh`；检查 greetd/PAM/dbus |
| Phosh 崩溃、dbus 符号错误 | dbus 与 dbus-libs 版本不一致 | `apk upgrade dbus dbus-libs` |
| 开机后无 Phosh、手动 `rc-service greetd start` 正常 | greetd 早于 dbus/DRM | `need dbus` + `zz-phosh.start` |
| 触摸无反应 | novatek 模块/固件未加载 | `dmesg | grep novatek`，等待 ~80 s 或重启 |

## Windows 下 fastboot 认不到手机（Zadig + DeviceInterfaceGUIDs）

如果 `fastboot devices` 为空、设备管理器里 `Android`（`VID_18D1&PID_D00D`）带感叹号：

1. **WinUSB 绑定**：用 [Zadig](https://zadig.akeo.ie) 给 `Android`（USB ID 18D1:D00D）
   装 **WinUSB** 驱动（Options → List All Devices 可列出其它设备）。装完设备状态变 OK，
   但 `fastboot devices` 仍可能为空。
2. **补接口 GUID**：fastboot.exe 是按硬编码接口 GUID 枚举设备的，Zadig 不会写这个。
   管理员权限在注册表
   `HKLM\SYSTEM\CurrentControlSet\Enum\USB\VID_18D1&PID_D00D\<序列号>\Device Parameters`
   下加一个 **REG_MULTI_SZ** 值 `DeviceInterfaceGUIDs`，内容
   `{F72FE0D4-CBCB-407D-8814-9ED673D0DD6B}`（已有其它 GUID 可保留，追加）。
   然后 `pnputil /restart-device "USB\VID_18D1&PID_D00D\<序列号>"` 或拔插 USB。
3. 之后 `fastboot devices` 应显示 `<序列号> fastboot`。
4. `fastboot flash boot pmos-boot-*.img` 会先报一句
   `Fetching super ... remote: 'unknown command'` 的错（设备没有 super 分区）——
   **可忽略**，看到 `Sending 'boot' OKAY` / `Writing 'boot' OKAY` 即成功。

⚠️ 在 Windows 上装 **Google USB Driver（android_winusb.inf）**要小心：它不含 PID_D00D，
   却会匹配 18D1:D001 的 pmOS 复合设备 → 变成 “Android Composite ADB Interface”，
   **NCM 网卡（UsbNcm Host Device）消失、SSH 断**。卸载该驱动包后恢复
   （`pnputil /delete-driver oemX.inf /uninstall /force`，编号以 `pnputil /enum-drivers` 实际为准）。
