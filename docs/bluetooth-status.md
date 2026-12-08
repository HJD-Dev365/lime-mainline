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
