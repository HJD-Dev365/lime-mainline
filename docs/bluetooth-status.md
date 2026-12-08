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
