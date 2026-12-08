# Bluetooth (WCN3990/WCN3988) 状态

## 结论：驱动链路已通，固件不匹配

手动加载 `hci_uart` 后 serdev 绑定成功（`serial0-0`，驱动 `hci_uart_qca`），
`/sys/class/bluetooth/hci0` 出现，说明 UART/流控/供电/pinmux 都正确。

但固件下载失败，循环报：

```
Bluetooth: hci0: QCA TLV with error stat 0x0 rtype 0x4 (0x10)
```

解释（drivers/bluetooth/btqca.c）：
- 期望的 TLV 响应 `rtype` 是 `EDL_TVL_DNLD_RES_EVT`，芯片回了 `0x4`（命令结果事件）
- `tlv_resp->result = 0x10`：芯片拒绝了 patch 段
- 说明 `qca/hmtbtfw20.tlv`（来自 vendor DTB 的 firmware-name）**与这颗 BT 芯片的 ROM/变体不匹配**

## 当前 DTS 配置（sm6115-xiaomi-lime.dts）

```dts
&uart3 {
	bluetooth: bluetooth {
		compatible = "qcom,wcn3990-bt";
		firmware-name = "hmtbtfw20.tlv", "hmtnv20.b10f";
		qcom,bt-sw-ctrl-gpio = <&tlmm 87 GPIO_ACTIVE_HIGH>;
		max-speed = <3000000>;
	};
};
```

## 设备上可用的固件（/lib/firmware/qca/）

- `hmtbtfw20.tlv` + `hmtnv20.{b10f,b112,b201,b202,bin}`（vendor/lime 命名）
- `crbtfw32.tlv` + `crnv32.bin` / `crnv32u.bin`（WCN3990 标准命名）
- `crnv21.bin`、`apbtfw10/11.tlv` 等其它芯片

## 下一步（设备重新上线后）

1. 抓 `modprobe hci_uart` 后的**完整 dmesg**（清空前加载），确认 hci_qca 检测到的
   chip/soc type 与 ROM version（日志中有 "QCA ROME Version" / soc_type 相关行）；
2. 若识别为 WCN3990/WCN3988，依次尝试 DTS `firmware-name`：
   - `"qca/crbtfw32.tlv", "qca/crnv32u.bin"`（标准 WCN3990 UART，最可能）
   - `"qca/crbtfw32.tlv", "qca/crnv32.bin"`
   - `"qca/hmtbtfw20.tlv", "qca/hmtnv20.b112"`（换 NVM 变体）
3. 每次改 DTB 后重新刷 boot 镜像测试（`apk add bluez` 可用 `bluetoothctl` 验证）。

## 2026-12-08 追加：芯片版本识别 & 自动固件名方案

清空 dmesg 后重新 `modprobe hci_uart`，完整日志：

```
Bluetooth: hci0: setting up wcn399x
Bluetooth: hci0: QCA Product ID   :0x0000000f
Bluetooth: hci0: QCA SOC Version  :0x40070120
Bluetooth: hci0: QCA ROM Version  :0x00000102
Bluetooth: hci0: QCA Patch Version:0x00000001
Bluetooth: hci0: QCA controller version 0x01200102
Bluetooth: hci0: QCA Downloading qca/hmtnv20.b10f
Bluetooth: hci0: QCA TLV with error stat 0x0 rtype 0x4 (0x1)
... (0x10) 循环
```

**重要发现**：DTS 里写的 `hmtbtfw20.tlv` / `hmtnv20.b10f` 是 **WCN7850 家族的命名**
（mainline btqca.c：`hmtbtfw` 只用于 QCA_WCN7850；WCN3990/3991/3998 用
`crbtfw%02x.tlv` + `crnv%02x.bin`，WCN3988 用 `apbtfw`/`apnv`）。所以驱动拿
vendor 风格文件名去要求 WCN399x 芯片，NVM 被拒绝（result 0x10）。

已改为**删除 DTS 的 `firmware-name` 属性**，让 btqca 按芯片 SOC/ROM 版本
自动选择 `qca/crbtfwXX.tlv` + `qca/crnvXX.bin`；如果对应文件不存在，驱动会
回退到 ROM 固件（`No patch/nvm-config found, run with original fw/config`），
蓝牙仍可能可用。

新 boot 镜像已生成：`pmos-boot-bt-auto.img`（设备重新上线后刷入验证）。
旧可用镜像：`pmos-boot-audio-v4.img`（fastboot 里 `fastboot flash boot` 可回退）。

## ⚠️ 已知问题：带音频模块的 warm reboot 可能挂起

2026-12-08 有两次 `sudo reboot` 后设备没有正常启动（USB 不枚举 / 落在
fastboot），需要长按电源键硬重启。怀疑与 ADSP/remoteproc 热重启有关
（音频模块加载过）。以后刷机测试前建议先 `rmmod` 音频模块或直接
`fastboot reboot`。


## ✅ 2026-12-08 结果：蓝牙工作

去掉 DTS 的 `firmware-name` 后，驱动按芯片版本自动选择固件：

```
Bluetooth: hci0: setting up wcn399x
Bluetooth: hci0: QCA SOC Version  :0x40070120
Bluetooth: hci0: QCA controller version 0x01200102
Bluetooth: hci0: QCA Downloading qca/crbtfw12.tlv
bluetooth hci0: Direct firmware load for qca/crbtfw12.tlv failed with error -2
Bluetooth: hci0: AOSP extensions version v0.96
Bluetooth: MGMT ver 1.23
```

缺少 `crbtfw12.tlv`/`crnv12.bin`（rom_ver=0x12）时，驱动**回退到 ROM 固件**，
控制器仍正常初始化。实测：

```
$ bluetoothctl show
Controller 00:00:00:00:5A:AD (public)
	Manufacturer: 0x001d (29)
	Version: 0x08 (8)
	Name: Xiaomi Redmi 9T / Redmi Note 9 4G (lime)
	Powered: yes
$ bluetoothctl --timeout 20 scan on
[NEW] Device 53:65:41:91:C3:47
[NEW] LE /org/bluez/hci0/dev_...
...（扫描到大量 BLE/经典设备）
```

### 已加入设备文件

- `device-files/etc/modules-load.d/lime-bt.conf`：开机自动 `hci_uart` + `btqca`
- `device-files/apply-device-files.sh` 会安装该文件

### 待完善

1. **BD address 是占位值** `00:00:00:00:5A:AD`，需要从原厂 persist/NV 读取真实 MAC
   （后续可从 `/persist` 或 bootloader `androidboot.btmacaddr` 注入）；
2. 找 `qca/crbtfw12.tlv` + `qca/crnv12.bin`（ROM 版本 0x12 的 patch/NVM），可提升
   兼容性/省电；现阶段 ROM 固件已能扫描。


## 2026-12-08 最终结论：ROM 固件模式（已可用）

### 找到了原厂固件，但协议不兼容

手机的 **`bluetooth` 分区（sde20）是 FAT16**，`/image/` 下是整族原厂固件：

```
apbtfw10/11.tlv  apnv10/11.bin      (WCN3988 系)
cmbtfw10/11/12.tlv cmnv10/11/12.bin (WCN3950 系)
crbtfw11/20/21.tlv crnv11/20/21.bin (WCN3990 系)  <- 本机芯片家族
```

提取方法：

```sh
dd if=/dev/disk/by-partlabel/bluetooth of=/tmp/btpart.bin bs=1M
mount -o loop,ro /tmp/btpart.bin /mnt/btpart   # 里面是 /image/*.tlv|*.bin
```

但把这批固件喂给 mainline btqca 时，芯片 ROM（0x102）对 TLV 下载返回
`result 0x10`（crbtfw21/crnv21）或 `0x14`（crbtfw20），全部拒绝。说明
**这版 ROM 使用的下载协议与 mainline qca_tlv_send_segment 不兼容**
（vendor 驱动/固件是 hmt 命名体系），短期内无法用原厂 patch/NVM。

### 最终采用的方案

DTS **不写 `firmware-name`**，让 btqca 按芯片版本自动选名：

```
QCA controller version 0x01200102 -> 需要 qca/crbtfw12.tlv（不存在）
-> 驱动回退 ROM 固件（无 patch/NVM）
-> hci0 正常注册，扫描可用
```

实测一次 12 秒扫描收到 **50 个设备事件**，`bluetoothctl devices` 列表正常。

### 已知遗留

1. **BD 地址仍是占位值 `00:00:00:00:5A:AD`**：
   - 原厂 MAC 不在 persist 分区（已确认），可能在工厂分区/烧录区或 NVM tag 里；
   - ROM 固件不支持 vendor 的 EDL_WRITE_BD_ADDR 改址命令（试过 DT `local-bd-address` +
     驱动 quirk，无效）；
   - 当前 ROM 固件下可正常扫描/连接，但地址非唯一，多设备环境下可能冲突。
2. 没有 patch/NVM 固件可能影响功耗/兼容性（ROM 固件功能完整，扫描/连接已验证）。
3. 提取的原厂固件保留在本地 `dumps/bt-firmware/`（不随仓库分发）。

### 最终设备配置

- `/etc/modules-load.d/lime-bt.conf`：`hci_uart` + `btqca` 开机自动加载
- bluez 服务 enabled
- DTS：`&uart3` + `qcom,wcn3990-bt`，无 firmware-name，无 local-bd-address
