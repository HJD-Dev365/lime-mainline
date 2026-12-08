# Wi-Fi MAC 地址固定（WCN3990）

## 问题

WCN3990 的 WiFi 固件返回的是无效 MAC（全零），ath10k 驱动会：

```
ath10k_snoc c800000.wifi: invalid MAC address; choosing random
```

于是每次开机 MAC 都随机 → 校园网/公共 WiFi 的 MAC 绑定、家长控制、
路由器白名单每次都要重新处理。

另外 pmOS 的 NetworkManager 默认 `wifi.scan-rand-mac-address=yes`，
扫描时还会再随机一次。

## 修复（两层）

### 1. 驱动层：从设备树读固定 MAC

`patches/wifi-mac/ath10k-dt-mac.patch`：在 `ath10k_mac_register()` 的
无效 MAC 检查之前，用 `of_get_mac_address()` 读取设备树里的
`local-mac-address`：

```c
if (!is_valid_ether_addr(ar->mac_addr) && ar->dev->of_node) {
	u8 dt_mac[ETH_ALEN];
	if (!of_get_mac_address(ar->dev->of_node, dt_mac))
		ether_addr_copy(ar->mac_addr, dt_mac);
}
```

DTS（`kernel-source/sm6115-xiaomi-lime.dts`）：

```dts
&wifi {
	/* 由 SoC 序列号 ce582c9b1220 派生的本地管理地址 */
	local-mac-address = [02 58 2c 9b 12 21];
	...
};
```

修复后 `ip link` 的 `permaddr` 固定为 `02:58:2c:9b:12:21`。

### 2. NetworkManager：不要再用随机/stable MAC

`device-files/etc/NetworkManager/conf.d/99-wifi-mac.conf`：

```
[device]
wifi.scan-rand-mac-address=no
```

已有连接（每个 Wi-Fi 网络）还需要一次性设置：

```sh
nmcli connection modify "<连接名>" 802-11-wireless.cloned-mac-address permanent
```

没有克隆 MAC 设置的新连接，NM 默认使用 "stable"（按机器+连接哈希的
固定伪随机值，跨重启也不变），可以满足 MAC 绑定场景。

## 验证（重启后）

```
$ ip link show wlan0
    link/ether 02:58:2c:9b:12:21 brd ff:ff:ff:ff:ff:ff
$ nmcli -t -f DEVICE,STATE,CONNECTION device status
wlan0:connected:GXWZY
```

MAC 跨重启保持 `02:58:2c:9b:12:21`，WiFi 自动连接正常。

## 说明

- 原厂真实 MAC 不在 persist 分区（已确认），可能在工厂分区/烧录区，
  因此这里使用**本地管理地址**（第一个字节 0x02，LAA 位），与 BT 的
  `02:58:2c:9b:12:20` 同源派生。
- 若之后找到原厂 MAC，只需改 DTS 的 `local-mac-address` 一处。
