# lime / pmOS 移植 — 当前状态（断电恢复用）

> 这台电脑出现过两次电池耗尽导致的硬件断电；本文件 + `logs/` + `artifacts/` 用于断电后快速恢复上下文。
> 最后更新：2026-11-22 14:53（内核 r3 构建中）

## 一句话状态

pmOS/Nura 已经能在这台红米 Note 9 4G 上启动并通过 USB 网络 SSH（旧内核 r1，DRM 为模块）。
**唯一未解决：屏幕显示**（面板初始化 -110 超时）。正在构建内核 r3（DRM 内置，禁用 OCMEM/AOSS-QMP）。

## 关键路径

- 工作区：`/root/dsh/lime-port`
- pmbootstrap：`tools/pmbootstrap`，workdir `/root/.local/var/pmbootstrap`
- pmaports（本地 fork，已含所有补丁）：`pmaports`，分支 `lime-port`
- 手机 SSH：`sshpass -p 147147 ssh user@172.16.42.1`（手机 USB 需连电脑；主机 IP 172.16.42.2）
- 分区映射（pmOS 内）：misc=`/dev/sde32`，dtbo=`/dev/sde42`，boot=`/dev/sde49`，userdata=`/dev/sda11`
- 所有备份：`dumps/`（boot.img/dtbo.img/persist/modem 等，勿删）

## 已可用（旧内核，pmos-debug-boot-raw.img）

- pmOS rootfs 在 userdata（ext4，已扩展到 103.7G），misc 已 erase，dtbo 已 erase
- 启动后 USB NCM 网卡出现（host 172.16.42.2，手机 172.16.42.1），SSH 可用
- 手机可上网（需要主机 NAT，见下）
- 已装包：fastfetch/htop/cmatrix/sl/git/python3
- 时钟每次启动是 1970（RTC 未持久化），需要 `date -s @<epoch>` 才能 apk

## 主机 USB 上网 NAT（每次主机重启后要重做）

```bash
sysctl -w net.ipv4.ip_forward=1
nft add table ip nat
nft add chain ip nat postrouting '{ type nat hook postrouting priority 100 ; }'
nft add rule ip nat postrouting oifname 'wlp0s20f3' ip saddr 172.16.42.0/24 masquerade
# 手机侧：
ip route replace default via 172.16.42.2 dev usb0
printf 'nameserver 223.5.5.5\n' > /etc/resolv.conf
```

## 显示问题时间线

1. pmOS 官方内核 config：`DRM_MSM=m`。模块 16~19s 才加载，此时面板初始化 DSI 命令 DMA 超时
   （`dsi_cmds2buf_tx: cmd dma tx failed ... ret=-110`），屏幕全白。
2. 我们之前的 7.2.3 测试镜像（`lime-test-boot-v6.img`）里 DRM 是**内置**的，面板 1.9s 初始化成功。
3. 尝试 1（r2）：DRM 内置，同时被迫打开 `QCOM_OCMEM=y`/`QCOM_AOSS_QMP=y` → **启动卡死**（无 USB/无 fastboot，按电源+音量下恢复）。
4. 尝试 2（r3，进行中）：DRM 内置 + `QCOM_OCMEM=n`/`QCOM_AOSS_QMP=n`，看是否能启动并点亮面板。

## 常用操作

```bash
# 编译内核（必须先插充电器、拔掉手机！）
./scripts/power-guard.sh && \
  (cd tools/pmbootstrap && python3 pmbootstrap.py --as-root \
     --aports=/root/dsh/lime-port/pmaports build --arch=aarch64 linux-nura-qcom-sm61x5)

# 把构建产物从 pmbootstrap 里抢救到工作区（断电不丢）
./scripts/checkpoint.sh kbuild-r3

# 用新内核包 + 旧 initramfs + dtb 打 boot.img
./scripts/make-pmos-bootimg.sh \
  /root/.local/var/pmbootstrap/packages/edge/aarch64/linux-nura-qcom-sm61x5-7.2.3-r3.apk \
  artifacts/<最后checkpoint>/boot/initramfs \
  artifacts/<最后checkpoint>/boot/sm6115-xiaomi-lime.dtb \
  pmos-boot-r3.img
```

## 下一步（r3 编完后）

1. 打 `pmos-boot-r3.img`，`scp` 到手机，`dd` 到 `/dev/sde49`，重启（见上次命令）。
2. 验证：SSH 回来 → `dmesg | grep -i panel` 不应再有 -110；`/sys/class/drm/card*-DSI-1/status` = connected；抓 `/dev/fb0` 截图。
3. 若 r3 仍卡死：恢复旧 boot（`pmos-debug-boot-raw.img`）→ 改用"模块版内核 + 把 msm/panel 模块放进 initramfs 提前加载"方案。
4. 显示搞定后：屏幕画测试图；然后 WiFi（ath10k_snoc 已加载但无 wlan0）、电池/充电、触摸（需从 Android 固件提取 novatek_ts_fw.bin）。

## 电源纪律（重要）

- 编译 / 长任务：**手机拔掉、充电器插着**；先跑 `scripts/power-guard.sh`。
- 刷机 / 调试：才把手机插回 C 口（1~2 分钟）。
- 手机独立运行 pmOS 时不需要连电脑。

## ✅ 2026-11-22 15:32 显示问题解决（工作区方案）

**结论：r1（pmbootstrap 官方镜像内核）+ 延迟加载显示模块 = 显示 + USB 同时工作。**

原因推测：msm DRM 在开机 udev 冷插拔阶段自动加载（约 16~19s）时，DSI 命令 DMA 会超时
（`-110`）；把加载推迟到 boot 完成后（local.d，sleep 8）再加载，面板初始化成功。

在 rootfs（userdata）上做的修改（持久生效）：
```
/etc/modprobe.d/blacklist-display.conf:
    blacklist msm
    blacklist panel_xiaomi_lime_nt36672d_xinli
    blacklist panel_xiaomi_lime_nt36672a_tianma
    blacklist panel_xiaomi_lime_ft8719_truly

/etc/local.d/display.start (755):
    #!/bin/sh
    sleep 8
    modprobe panel-xiaomi-lime-nt36672d-xinli 2>/dev/null
    modprobe msm 2>/dev/null
```
`local` 服务已在 default runlevel（原本就有）。

验证结果：
- `dmesg`: `msm_dpu ... fb0: msmdrmfb`（38.4s），没有 `Failed to initialize panel`
- `/sys/class/drm/card1-DSI-1` = connected/enabled，模式 1080x2340
- `/sys/class/backlight/backlight` 亮度 7
- framebuffer 抓图可见日志文字（截图：`screen-auto-display.png`）

已知小问题：
- 切换时有一串 `arm-smmu Unhandled context fault`（旧 simpledrm framebuffer 地址），
  不影响画面；后续可考虑 `CONFIG_DRM_SIMPLEDRM=n` 或更优雅的加载顺序。
- “fb0: sys_imageblit: framebuffer is not in virtual address space” 警告无害。

**当前 boot 分区 = pmos-boot-golden.img（= pmos-debug-boot-raw.img，r1 内核 + pmOS initramfs）。**

下一步：触摸（需先找 novatek_ts_fw.bin 固件）、WiFi（ath10k_snoc 无 wlan0）、电池/充电。

## 2026-11-22 15:40 触摸进展

### 已找到触摸固件（关键突破）
Android `super` 分区（pmOS 里 `/dev/sda10`）用的是 Android 动态分区（LP metadata）。
解析元数据（geometry @4096, metadata slot @0x3000, header ver 10.0）得到 vendor 分区：
- 起始扇区 4,234,240（×512 = 2,167,930,880 字节），大小 1,866,792 扇区（911.5 MB）
- 提取并挂载后找到：
  `nt33672d_xinli_novatek_ts_fw.bin`（139264 字节，sha256 d406724f…）
  `nt33672d_xinli_novatek_ts_mp.bin`
- 已保存到工作区 `fw-touch/`，并已复制到手机 `/lib/firmware/`。

### 固件文件里其它可用变体
nt33672a_tianma / nt33672a_truly / nt33672d_tianma 的 fw+mp，
以及 focaltech_ts_fw*.bin（不同触摸 IC 变体），都在同一 vendor 分区里。
另外 vendor/etc 里有 qdcm 面板校准 xml。

### 驱动移植
已启动后台子代理（touch-driver）移植 99degree/linux nt36xxx SPI 驱动 + 小米官方
NT36672A 驱动到 `src/linux-7.2.3`，按 r1 内核 config 编译成模块；
产出应在 `touch-out/`，状态在 `notes/TOUCH-PORT-STATUS.md`。

### 显示修复的遗留问题（未解决）
启用 /etc/local.d/display.start（延迟加载 msm）后显示正常，但手机约 1~2 分钟后会重启；
logbookd 里记录的是**干净关机流程**（openrc "Will stop ..."），触发者未知（可能是
SMMU context fault 风暴后的某种看门狗/服务行为）。为稳定起见目前把 display.start
改名 .disabled；触摸测试完成后再回头解决。

## 2026-11-22 15:58 更新
- 显示延迟加载改为 **sleep 20**（原 8 秒）后，实测稳定运行 6+ 分钟无重启 → 之前
  "1~2 分钟重启"可能是 sleep 8 时加载太早导致（未最终确认）。device 包已更新并提交。
- 触摸驱动 v1：模块编译/加载成功，vermagic 匹配，DTB 触摸节点（spi0.0,
  compatible=novatek,nt36672a-spi, reset-gpios=TLMM 103 (ACTIVE_LOW),
  vdd=PM6125 L9, firmware-name=nt33672d_xinli_novatek_ts_fw.bin, spi-max-frequency=8160000）
  绑定成功，但 `/proc/bus/input/devices` 无设备：
  `NVT touch IC hw not found i=6 list=13` / `check chip version step(2) ret=-2`。
  read_skew=0/2 结果相同。已把日志发回驱动子代理做 v2（加原始 SPI dump/调速/供电检查）。
- 新 boot 镜像：`pmos-boot-touch.img`（含触摸 DTB，已刷入 boot 分区）。
- 触摸模块：`touch-out/novatek-nt36xxx-spi.ko`；固件已在手机 `/lib/firmware/`。

## 2026-11-22 16:12 触摸突破：SPI 通了、芯片识别成功 🎉

根因：**DTS 漏了 SPI 总线 pinctrl**（vendor: gpio6/gpio7/gpio71 = qup2 的 SPI 信号，
gpio80 = qup2 CS0）。给 &spi2 加
`pinctrl-0 = <&qup_spi2_default &qup_spi2_cs>` / `pinctrl-1 = <&qup_spi2_sleep &qup_spi2_cs_sleep>`
后 SPI 立即通信。

成功参数（驱动 v2）：
```
insmod novatek-nt36xxx-spi-v2.ko trim_addr_new=0x1F64E read_skew=0
→ trim read: ff 0a 00 00 72 66 03
→ This is NVT touch IC 036672 (mapid 2, hw_crc 1)
→ input: nt36xxx_spi_0 (event3)
→ probe ok! / Touch IC fw loaded ok
```
- 已安装到手机：`/lib/modules/7.2.3-sm61x5/extra/novatek_nt36xxx_spi.ko`
- `/etc/modprobe.d/novatek-touch.conf`: `options novatek_nt36xxx_spi trim_addr_new=0x1F64E read_skew=0`
- `/etc/local.d/touch.start`: sleep 30; modprobe novatek_nt36xxx_spi
- 新 boot 镜像（含触摸 DTB pinctrl）：`pmos-boot-touch-working.img`
  源 DTB：`touch-out/sm6115-xiaomi-lime-touch-pinctrl.dtb`

已知问题（v3 修复中）：
- 固件加载完成后 **rmmod 挂死**（模块 refcount -1，load 飙升）
- **reboot 也卡死**（需要用户强制断电重启一次）

待验证：**实际触摸事件**（用户回来后用 /tmp/read_touch.py 读 event3 验证坐标）。

## 16:20 当前手机现场（等用户回来操作）
- 手机仍可 SSH；模块 `novatek_nt36xxx_spi` refcount = -1（rmmod 卡死中），但触摸 input 设备
  `event3 (nt36xxx_spi_0)` 仍注册、IRQ 163 已注册。
- **reboot/rmmod 都会卡死**（v3 修复中）；需要用户**长按电源 10~15 秒强制断电重启**一次。
- 重启后会自动：display.start（sleep20 加载 msm）→ touch.start（sleep30 modprobe 触摸）。
- 触摸测试脚本：`/root/touch-test.py`（在手机上，sudo python3 /root/touch-test.py 30），
  它会找到 nt36xxx_spi_0 对应的 event 设备并打印多点坐标。

## 16:30 触摸 v3（修复 rmmod/reboot 挂死）
- `touch-out/novatek-nt36xxx-spi-v3.ko`（621,968 B, sha256 5bac3125…）已传到手机 `/root/novatek-v3.ko`
- 改动：私有 ordered workqueue + 显式 remove（disable_irq→cancel_delayed_work_sync→destroy_workqueue）
  + shutdown 回调 + IRQ recover 防风暴；默认参数固化为 read_skew=0、trim 先 0x1F64E 后 0x3F004。
- 待用户强制断电重启后：把 /lib/modules/.../extra/novatek_nt36xxx_spi.ko 换成 v3，
  然后验证 rmmod/insmod/reboot 不卡 + 触摸事件。

## 16:58 v3 验证结果 ✅
- `modprobe novatek_nt36xxx_spi`（v3）：probe ok，TI=036672，fw loaded。
- `rmmod`：**0.07s 返回**，日志：
    remove: start (status=0x1a) → remove: irq 163 disabled → remove: delayed work cancelled, wq destroyed → remove: done
- `reboot -f`：**正常重启**（之前会卡死），重启后显示自动加载（msm/msmdrmfb/connected），
  触摸自动加载已临时禁用（等待 v4 事件解析修复）。
- 触摸事件已经能上报，但坐标解析错位（X/Y 恒在 161~175），需要 v4 把事件缓冲区读取偏移
  与 trim 读取偏移分开（v4 开发中）。

## 17:05 v4 实机 Oops（坐标不对的真正根因）
`nt36xxx_download_firmware` 在 workqueue 里触发内核 Oops：
```
Unable to handle kernel paging request at virtual address ffff800082881000
Internal error: Oops: 0000000096000007 [#1] SMP
pc : nt36xxx_download_firmware+0x15c/0xe58 [novatek_nt36xxx_spi]
Workqueue: nvt-ts-spi0.0 nt36xxx_download_firmware
```
结果：固件没真正下载成功（IC 停留在 bootloader 模式），EVENT_BUF 读到的是 bootloader 垃圾
（`02 0a 0a ff ff ...`，每指坐标恒 175/175）；模块 refcount=-1、rmmod/reboot 再次卡死。
→ v5 正在修 hw_crc=1 固件下载路径（按 vendor v-fw_update.c 对齐 CRC/长度/分区解析 + 判空）。
完整 dmesg: logs/oops-touch-v4.log

## 17:12 v5 实机结果（重大进展，卡最后一步）
v5 修复了 Oops（UAF），完整固件解析成功：17 个分区（ILM 0x1239F、DLM 0x4A27、
Header、2×Overlay），全部 programmed；FW_VER=0x0A/0xF5 校验通过。
但下载收尾失败：
- BOOT_RDY 回读 = 0x04（期望 0x01/0x00→0x01）
- RESET_COMPLETE 回读 `00 01 01 01 00 10`（期望 0xa0..0xaf）
- FWINFO 回读 `32 59 ff ff...`
- BLD 长度/CRC 寄存器回读不匹配（0x3F118 → ff ff ff）
→ 固件 reset 状态达不到 INIT；疑似 BLD 寄存器写入/回读、或 SRAM 写入未真正生效。
`fw_chunk=16384/4096` 结果相同。v6 正在修（加 SRAM 回读校验 + 逐字节对齐 vendor）。
日志：logs/fw-v5-fail.log

## 17:15 SPI 读对齐新线索
- read_mode=1/skew=2：trim 正确，但寄存器读垃圾（BOOT_RDY=0x04、RESET_COMPLETE=00 01 01 01 00 10）
- read_mode=0/skew=1：BOOT_RDY=0x00（正确值！），但 trim 读全 0 → probe 失败
→ 两种模式各对一半，说明书 "payload 起始偏移随读长度变化" 的处理有系统性问题；
v6 将加 raw tx/rx hex dump 定位真实偏移。

## 17:25 读/写路径深挖
- v8 读配置矩阵：mode0/skew1、mode1/skew2、mode0/skew2、mode1/skew1 四种组合，
  **SRAM 回读全部 bad=32**；两次独立运行读到同一段"垃圾"内容（确定性数据，
  可能是未初始化 SRAM / 或读错地址）。
- 当前驱动读回调地址解析确认：get_unaligned_le32 正确（[reg] addr=0x3F10D）。
- vendor 对照：nvt_write_sram = 每 63KB chunk 重设 page；nvt_read_ram = N 字节 payload
  用 N+2 拍 transfer、payload 从 rbuf[2] 开始（与 mode1/skew2 一致）。
- vendor nvt_bootloader_reset 还写 SPI_RD_FAST(0x3F310)=0；nvt_fw_crc_enable 先
  set_page(EVENT_BUF) 再写 0x60=0、0x50=0xAE；nvt_boot_ready 写 1 后 mdelay(5)。
- 下一步（v9）：驱动里加 SRAM pattern 写-读自检 + raw rx dump，判定"写没落地"还是
  "读错位"；同时核对 bootloader reset 的 SPI_RD_FAST 与顺序。

## 17:32 v9 关键发现：SPI_RD_FAST=0 会破坏 IC 读状态
- v9 在 bootloader reset 里写 SPI_RD_FAST(0x3F310)=0 后，trim/所有读全变 0，probe 失败；
  且 rmmod/insmod 不恢复，必须断电重启（寄存器状态在 IC 内部）。
- 重启后 v8 验证 trim 恢复（0a 00 00 72 66 03）、probe ok。
- 结论：我们的读帧 (mode1/skew2 = vendor CTP_SPI_READ) 必须在 SPI_RD_FAST 保持默认时使用；
  v10 将跳过该寄存器写（或仅在下载阶段参数开启）。

## 18:05 v11 自检结论（重要）
- 读：trim 地址 0x1F64E 用 mode0/mode1 都能读到正确 ID（随 skew 平移）；
- 0x2F000/0x00000/0x27110 用 **mode0 读回全 0xff**（像"未写入"），**mode1 读回每次随机不同**（疑似 DMA/缓冲区问题或读协议不对）；
- 四种写帧（wmode0/1/2/3）写 16B pattern 后，所有读配置都读不回 pattern（bad=16/16）；
- 写帧本身打印正确（page=ff 00 00，frame=80 a5 5a c3...），ret=0；
- 结论：**写没有真正生效**（至少 SRAM 区），读在 mode0 下看起来是"空 SRAM"。
- 下一步（v12）：① 验证寄存器写读（写 0x3F0FE=0x69 后读回）；② 加 page-select→传输之间的 delay 参数
  （vendor spi-geni-qcom 有 cs-clk-delay=200，主线 geni 没有）；③ 所有 SPI 缓冲改为 DMA-safe
  （当前短读用栈 buffer，geni 若用 DMA 会出事）；④ 复刻 vendor cs-clk-delay/inter-word-delay。

## 18:15 v12 结论：问题在 geni SPI 控制器时序
- DMA-safe 缓冲修复未改变现象：寄存器/SRAM 读写仍随机（写 0x3F10D=0x01 后读回随机）；
- 但 trim 地址 0x1F64E 每次都读对（16 字节读能看到 ID 随 skew 平移）；
- spi_rd_fast_disable=1（先 reset 再关 fast read）后 trim 正常、其它访问依旧随机；
- 除 trim 特殊路径外 xdata 访问不可靠 → 指向 geni SPI CS/时钟相位：
  vendor spi-geni-qcom 有 spi-cs-clk-delay=200 / spi-inter-words-delay=0
  （vendor lime dts），主线驱动不解析。
- 下一步（v13）：从 lime-q-oss 拉 vendor spi-geni-qcom.c，对照主线实现 CS 延迟支持，
  单独重编 spi-geni-qcom.ko（模块，不用重编内核），实机验证。

## 18:00 触摸调试阶段性总结（v14 结论）
**已完成**：pmOS 启动/显示/USB/SSH 都正常；触摸驱动能 probe（芯片识别 NT36672A TI=036672）、
注册 input 设备（event3）；DTS（SPI pinctrl、GPIO、vdd）正确；固件文件解析正确。
**未解决**：固件下载失败。关键证据：
- trim 区（0x1F64E）读稳定且正确；其它 xdata 地址（0x2F000/0x3F10D/0x21C00）读取**不稳定**
  （同一配置连读 4 次结果各不相同）或返回"滑动流"；写 SRAM/寄存器后读回不匹配。
- 尝试过：多种读/写帧（write_then_read / 全双工 / 单 message CS 保持 / 单 transfer）、
  4 种写帧 × 8 种读配置、page select 编码 3 种、SPI 速度 1MHz/4MHz/9.6MHz、SPI mode 0/3、
  SE_SPI_DELAY_COUNTERS=0x232000（cs_clk=200，vendor 同款）、DMA-safe 缓冲、原始 SPI 探测模块
  （tools/spi-probe）——均未让 xdata 读写变可靠。
- 结论：问题在 **GENI SPI 控制器层与这版 bootloader IC 的配合**，可能需要：
  1) 用逻辑分析仪抓 Android 下的真实 SPI 波形做参照；
  2) 对照移植 vendor spi-geni-qcom 的更多细节（cs-clk-delay 已试，还有 GSI/cs demux 等）；
  3) 或者接受用 vendor 内核的 touch 驱动方案（将来换 Android 侧方案）。
- 当前手机状态：触摸模块已卸载、自动加载已禁用；显示正常。全部日志/产物已 checkpoint。

## 18:25 WiFi 进展与结论
已修复：
- PM6125 L8/L16/L17/L23 之前被内核关闭 → 改为 `regulator-always-on`，并按 vendor 配置设电压：
  L8=0.64V（vendor qcom,vdd-cx-mx-config=<640000 640000>）、L16=1.8V、L17=1.304V、L23=3.0-3.312V。
  regulator_summary 确认全部 enabled。
- 启动 cmdline 增加 log_buf_len=4M（防 SMMU 刷屏冲掉日志）。
未解决：
- ath10k_snoc probe 静默成功（收不到任何 dev_info/err），但 QMI WLFW 服务始终不出现，
  wlan0 不创建。日志里没有 ath10k/QMI 任何输出 → 问题在 WCN3990 芯片自身没起来/没暴露 QMI 服务。
- 手动启动 modem remoteproc（state started,running）后重载 ath10k 仍无变化。
- 根因方向：WCN3990 的 QMI WLFW 服务需要正确的固件加载路径（vendor 用 ICNSS/QMI 从 Q6 或
  芯片 ROM 提供），主线 sm6115 可能缺 remoteproc/QRTR 传输节点，或需要 userspace tqftpserv 等。
- 已把触摸调试整理成英文报告：notes/PUBLIC-REPORT-en.md（可直接发论坛/GitLab issue）。

## 2026-11-24 上午：bit-bang 探针（重大诊断工具）
- 新增临时 DTS 节点 + 内核模块 `tools/bitbang-probe/`：把 QUP2 四根脚当 GPIO 软件模拟 SPI。
- 确认总线物理映射：SCLK=GPIO71、MOSI=GPIO7、MISO=GPIO6、CS=GPIO80（SPI mode0 上升沿采样）。
- bit-bang 下 trim 读 8/8 稳定正确（0a 00 00 72 66 03）；其它页面读为 0xFF（干净启动时）
  或写入后变成不可重复的“滑动流”。
- 写/读配对测试（BOOT_RDY/SWRST_N8/BLD_CRC_EN）：写入值从不回读；每次写后读会短暂变成流。
- vendor 初始化序列（ENG_RST→释放复位→SWRST→SPI_RD_FAST=0）复刻后行为不变。
- 结论：总线没问题（GENI 与 bit-bang 表现一致），问题在 IC 未进入/未暴露 bootloader xdata 接口，
  写入疑似被忽略；需要逻辑分析仪抓 Android 下的真实 SPI 波形作为参照。
- 已恢复：手机刷回 pmos-boot-wifi-v3.img（干净状态，显示正常），bitbang 模块/源码保留待用。
