# 下次继续（2026-11-30 周末）

## 当前状态（2026-11-24 收尾）
- 手机已刷回 `pmos-boot-wifi-v3.img`，显示正常、SSH 可用（user@172.16.42.1 / 147147）
- 触摸：驱动/固件/DTB/输入设备都就绪，但 IC 固件下载卡住
- 今天结论：bit-bang 证明 **SPI 总线没问题**（GENI 与软件 SPI 表现一致），
  问题在触摸 IC 侧：写入疑似被忽略、xdata 接口没打开
- 全部证据：`notes/PUBLIC-REPORT-en.md`（含 bit-bang 章节）、`artifacts/bitbang-probe/`

## 下次优先做（按顺序，零预算方案）
1. **不需要买任何硬件**。可选免费路线：
   a) **社区合作**：把更新版报告发出去，请有逻辑分析仪的人抓 Android 波形（很多 lime/nt36xxx 玩家有）；
   b) **纯软件逆向**（最推荐先做）：用 bit-bang 精确复刻 vendor `Boot_Update_Firmware` 全流程
      （bootloader reset → 写 SRAM → BLD CRC 寄存器 → BLD_CRC_EN → HOST_CMD 0xAE → BOOT_RDY=1
      → 轮询 reset state），每一步都回读校验，定位第一个“写不进去/读不对”的点；
   c) 若手头有旧 Arduino / ESP32 / Raspberry Pi：ESP32 可做 SPI 从机监听（9.6MHz 勉强可行），
      抓一次 Android 下触摸驱动初始化即可；
   d) pstore 大法（免费但重）：用 MiCode lime-q-oss 源码编译一个加了 SPI 打印的 vendor kernel，
      日志写进 pstore/ramoops，开机 Android 后回到 Linux 读出完整 SPI 波形。
2. **发布英文报告**（更新版，证据更硬）：
   - pmaports GitLab issue / postmarketOS 论坛 / GitHub 99degree/linux / XDA（可出中文版）
3. 拿到波形后：用 `tools/bitbang-probe/` 复刻，再决定改 GENI 驱动还是采用 bit-bang 驱动
4. 其它可并行：WiFi（WCN3990 QMI 启动链路）、电池/充电（PMI632）、音频

## 恢复命令
```bash
# 连手机
ssh user@172.16.42.1          # 密码 147147
# 刷 boot（手机可 SSH 时）
scp pmos-boot-wifi-v3.img user@172.16.42.1:/tmp/
ssh user@172.16.42.1 'echo 147147 | sudo -S dd if=/tmp/pmos-boot-wifi-v3.img of=/dev/sde49 bs=4M conv=fsync && sudo reboot -f'
```
注意：dtbo 保持 erase；软件重启卡死时长按电源 10~15 秒。

## 关键文件
- `STATUS.md` / `lime-linux-port-progress.txt`：完整进度
- `notes/PUBLIC-REPORT-en.md`：触摸技术报告（待发布）
- `notes/TOUCH-PORT-STATUS.md`：触摸移植细节
- `pmos-boot-wifi-v3.img`：当前 boot 镜像
- `tools/bitbang-probe/`：bit-bang 探针（源码+模块）
- 桌面 `红米Note9-4G-Linux移植产物/`：完整产物包（55 文件 + sha256）

下次直接说“继续，看 NEXT-SESSION.md”即可。

## 2026-11-25 新增：USB-TTL 到了
- 已到货，等放学后插上电脑，先识别芯片：
  - `FT232H/FT2232H`（MPSSE）→ 可当 PC 端 SPI 主机（~30MHz），直接驱动触摸 IC 做协议实验，
    甚至能做简易 SPI 抓包 → 这是最好的免费替代方案
  - `CH340/CP2102/PL2303`（普通 UART）→ 做串口控制台/日志
- 注意：普通 UART 无法抓 9.6MHz SPI；FT232H 可以。
- 插上后检查：`ls /dev/ttyUSB* /dev/ttyACM*`、`/sys/bus/usb/devices/*/idVendor`、驱动模块。
- 若为 FT232H：用 MPSSE 库（pyftdi / libmpsse）写脚本模拟 vendor SPI 序列（page select、读写帧），
  逐步验证触摸 IC 的 bootloader 握手 → 完全零成本路线。

## 2026-11-25 晚：USB-TTL 实测结果
- 芯片：**CH340**（USB ID 1a86:7523，ch341 驱动），设备 /dev/ttyUSB0
- TX-RX 短接回环测试：9600 ~ 2,000,000 baud 全部正常回显 ✅
- 能力结论：**纯 UART，不支持 MPSSE / 不能当 SPI 主机或 9.6MHz SPI 抓包**；
  主要用途是串口控制台/日志。
- 若要用于手机调试，需要手机主板上的 UART 测试点（1.8V 电平，需分压/电平转换，
  要拆后盖）——风险较高，暂不推荐。
- 触摸问题仍需软件路线：继续逆向 vendor 驱动/固件下载序列，或社区帮忙抓 SPI 波形。

## 2026-11-25 晚：UART 探针尝试（未成功）
- USB-TTL = CH340（/dev/ttyUSB0），回环测试正常（9600~2Mbaud）。
- 用户徒手按住手机主板焊点（自称 UART 焊点），远程重启手机抓串口：
  - 10 分钟仅收到 67 字节单字节噪声，无任何可读 bootloader 日志；
  - 判断：TX 焊点可能没找对 / 接触不稳 / 该机 bootloader 可能关闭 UART 输出。
- 已刷入 UART 调试 boot 镜像 `pmos-boot-uart.img`（启用 uart4 + gpio12/13，
  console=ttyMSM0,115200n8）——下次重启后内核日志会从 UART 输出。
- 若继续 UART 路线：需要用户拍焊点照片确认位置 + 用胶带/夹子固定线（解放双手），
  再远程重启抓完整日志。否则继续软件路线（vendor 驱动逆向 / 社区抓波形）。
