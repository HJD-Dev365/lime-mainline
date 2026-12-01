# Novatek NT36672A SPI 触摸驱动 — 移植状态（可编译 .ko 版）

最后更新：2026-11-22 15:50（子任务 touch-driver）
目标内核：`linux-nura-qcom-sm61x5` **7.2.3-r1**（手机上 `uname -r` = `7.2.3-sm61x5`）
状态：**v1 模块编译通过；v2 调试版（2026-11-22 16:00）已按实机失败日志加入原始字节 dump / SPI 参数 / 电源调试，vermagic 仍与目标内核完全一致、符号全部可解析。实机测试由 lead 执行。**

---

## 0. TL;DR

| 项目 | 结果 |
|---|---|
| 驱动源码 | `src/linux-7.2.3/drivers/input/touchscreen/novatek/`（core + spi + 头文件） |
| Kconfig 开关 | `CONFIG_TOUCHSCREEN_NOVATEK_NT36XXX_SPI` |
| 模块文件 | `touch-out/novatek-nt36xxx-spi.ko`（590,248 B，sha256 `a21e760d…`） |
| vermagic | **`7.2.3-sm61x5 SMP preempt mod_unload aarch64`**（与目标内核逐字节一致） |
| 未定义符号 | 77 个，**目标内核 System.map 全部存在（0 missing）**（`scripts/check-ko-symbols.sh`） |
| DTB | `touch-out/sm6115-xiaomi-lime-touch.dtb`（62,988 B），已含 `touchscreen@0` 节点 |
| 固件 | `touch-out/nt33672d_xinli_novatek_ts_fw.bin`（139,264 B，NVT 头/版本校验通过） |
| 实测 | ❌ 未做（按约束不连接/不刷手机） |

产物校验和见 `touch-out/SHA256SUMS`：

```
a21e760d0d12f7fbae18d6c8688cc48ec0f52c442541ecf73daae4cd012e0edc  novatek-nt36xxx-spi.ko
d406724ffc96b5e05990a2878a3cc7d333cafa34ad356ca06ac948e81c6b09ef  nt33672d_xinli_novatek_ts_fw.bin
6ce7e0282e778e657d10738f65148d0e4c211a66143369c159ef39936c429972  sm6115-xiaomi-lime-touch.dtb
```

---

## 1. 新增 / 修改的文件

### 新增（驱动本体，GPL-2.0）

```
drivers/input/touchscreen/novatek/
├── Makefile            # novatek-nt36xxx-spi-y := nt36xxx_core.o nt36xxx_spi.o
├── nt36xxx.h           # 寄存器/事件/芯片数据声明（MAX_SPI_FREQ_HZ=12MHz）
├── nt36xxx_core.c      # 公共逻辑：复位、trim 识别、IRQ 上报、固件下载、PM、panel follower
└── nt36xxx_spi.c       # SPI 传输层（vendor 帧格式）、regmap、compatible、chip data
```

来源与许可证（已保留版权头）：
- 蓝本：`99degree/linux` 分支 `nt36xxx` 的 `nt36xxx_core.c` / `nt36xxx_spi.c` / `nt36xxx.h`
  （GPL-2.0-only；Copyright Novatek / Xiaomi / AngeloGioacchino Del Regno / George Chan）。
- 协议/内存映射/校验：小米官方 `MiCode/Xiaomi_Kernel_OpenSource` 分支 `lime-q-oss`
  `drivers/input/touchscreen/NT36672A/`（GPL-2.0+，vendor 授权来源）。
- 参考文件已下载到 `refs-touch/`（便于比对）。

### 修改（只动了触摸相关）

| 文件 | 改动 |
|---|---|
| `drivers/input/touchscreen/Kconfig` | 新增 `config TOUCHSCREEN_NOVATEK_NT36XXX_SPI`（tristate，depends SPI/OF/DRM，帮助文本含模块名） |
| `drivers/input/touchscreen/Makefile` | 新增 `obj-$(CONFIG_TOUCHSCREEN_NOVATEK_NT36XXX_SPI) += novatek/` |
| `arch/arm64/boot/dts/qcom/sm6115-xiaomi-lime.dts` | 新增 `&spi2` 触摸节点 + `ts_int_default` / `ts_reset_default` pinctrl + gpio/irq 头文件 |

未动面板/背光/LED 等已有改动；未 git commit；未改 pmaports。

---

## 2. 相对蓝本的关键适配（实机前必读）

1. **SPI 读偏移可调（最重要）**
   - vendor：`page select (3B)` → 发 1 字节地址 + dummy，**接收数据从 rx[2] 起**；
   - 99degree 社区驱动：数据从 `rx[0]` 起（偏移 0）。
   - 本移植默认 **`read_skew=2`（vendor 协议）**，模块参数可覆盖：
     `insmod novatek-nt36xxx-spi.ko read_skew=0`
   - 如果 trim ID 读出来是全 0/全 FF，先试 `read_skew=0`。

2. **芯片识别（trim ID）**
   - 先读 vendor 新地址 **0x3F004**（7 字节），失败回退旧地址 **0x1F64E**；
   - NT36672A 条目 `0A FF FF 72 66 03` 已标 `hw_crc = 1`（vendor 定义）。

3. **固件下载按 hw_crc=1 路径修正**
   - ILM/DLM 长度寄存器写入：hw_crc==1 时写 **2 字节**，hw_crc>1 写 3 字节（对齐 vendor）；
   - golden checksum 仍写 4 字节；
   - 下载前校验：固件尾部 4KB 边界有 `NVT`/`MOD`，且 `FW_VER + FW_VER_BAR == 0xFF`。

4. **复位/电源时序**
   - 硬件复位：`reset-gpios`（active-low）assert 10ms → release 10ms → 软件 ENG_RST(0x7A... 0x5A)；
   - 供电改为**可选**：lime 只接了 `vdd = PM6125 L9`（与面板共享），`vio/vio2/vio3` 不存在时跳过，
     不再因 `devm_regulator_bulk_get` 失败而 probe 失败。

5. **panel follower / 时序**
   - 触摸节点加了 `panel = <&panel>`，驱动会 `devm_drm_panel_add_follower()`，
     在 `panel_prepared` 回调里做固件下载；当前手机 rootfs 是「local.d 延迟加载 msm/panel（约 38s）」，
     **建议在该脚本 `modprobe msm` 之后再 `modprobe novatek-nt36xxx-spi`**；
   - 若 follower 注册失败（panel 尚未注册），自动回退为 **14s 延迟下载**（vendor 行为）。

6. **中断**
   - DTS 用 `interrupts-extended = <&tlmm 93 IRQ_TYPE_EDGE_RISING>`；
     vendor DT flags `0x2001`（低有效）与 vendor 代码 `EDGE_RISING` 矛盾；
   - 若触摸无反应但 probe/固件都成功：把 DTS 改成 `IRQ_TYPE_EDGE_FALLING`（或反之）再试。

7. **CS 号**
   - 使用 `reg = <0>`（SM6115 物理只有 CS0；vendor DT 写 1 但 vendor 驱动强制 chip_select=0）。

8. **SPI 频率**
   - 9.6 MHz（`0x927c00`），模块侧上限放宽到 12 MHz；
   - 通信不稳先降到 `4800000`。

---

## 3. DTS 片段（实际写入 `sm6115-xiaomi-lime.dts`）

```dts
#include <dt-bindings/gpio/gpio.h>
#include <dt-bindings/interrupt-controller/irq.h>

/* Novatek NT36672A SPI touchscreen (host-download firmware, CS0 on this board) */
&spi2 {
	status = "okay";

	touchscreen@0 {
		compatible = "novatek,nt36672a-spi";
		reg = <0>;
		spi-max-frequency = <9600000>;

		interrupts-extended = <&tlmm 93 IRQ_TYPE_EDGE_RISING>;
		reset-gpios = <&tlmm 103 GPIO_ACTIVE_LOW>;

		pinctrl-0 = <&ts_int_default &ts_reset_default>;
		pinctrl-names = "default";

		/* panel-follower link: lets the driver wait for panel prepare */
		panel = <&panel>;

		/* IOVCC 1.8V, shared with the panel on PM6125 L9 */
		vdd-supply = <&pm6125_l9a>;

		firmware-name = "nt33672d_xinli_novatek_ts_fw.bin";

		touchscreen-size-x = <1080>;
		touchscreen-size-y = <2340>;

		status = "okay";
	};
};

&tlmm {
	ts_int_default: ts-int-default-state {
		pins = "gpio93";
		function = "gpio";
		drive-strength = <2>;
		bias-pull-up;
	};

	ts_reset_default: ts-reset-default-state {
		pins = "gpio103";
		function = "gpio";
		drive-strength = <2>;
		bias-disable;
	};
};
```

已编译验证：`build-ko/arch/arm64/boot/dts/qcom/sm6115-xiaomi-lime.dtb` 内可见
`compatible="novatek,nt36672a-spi"`、`panel=<&panel>`、`firmware-name`、1080×2340 等属性。

---

## 4. 重新编译（脚本，推荐）

```bash
cd /root/dsh/lime-port
./scripts/build-touch-module.sh      # 自动取 r1 config、建 build-ko、编译模块 + dtb、更新 touch-out/
./scripts/check-ko-symbols.sh touch-out/novatek-nt36xxx-spi.ko   # 符号对照目标 System.map
```

手动等价命令：

```bash
mkdir -p build-ko
tar -xzf artifacts/*display-working/apks/linux-nura-qcom-sm61x5-7.2.3-r1.apk -C /tmp/r1-cfg
cp /tmp/r1-cfg/boot/config build-ko/.config
src/linux-7.2.3/scripts/config --file build-ko/.config -m TOUCHSCREEN_NOVATEK_NT36XXX_SPI -d MODULE_SIG_ALL
make -C src/linux-7.2.3 O=$PWD/build-ko ARCH=arm64 LLVM=1 olddefconfig

# ⚠️ 关键：vermagic 陷阱。内核树是 git worktree，dirty 时 setlocalversion 会追加 "+"，
# 得到 "7.2.3-sm61x5+"（与手机内核不匹配，insmod 会 invalid module format）。
mv src/linux-7.2.3/.git /tmp/linux-git.bak
rm -f build-ko/include/generated/utsrelease.h build-ko/include/config/kernel.release
make -C src/linux-7.2.3 O=$PWD/build-ko ARCH=arm64 LLVM=1 -j$(nproc) modules_prepare
make -C src/linux-7.2.3 O=$PWD/build-ko ARCH=arm64 LLVM=1 -j$(nproc) \
     M=drivers/input/touchscreen/novatek KBUILD_MODPOST_WARN=1 modules
mv /tmp/linux-git.bak src/linux-7.2.3/.git          # 记得恢复！
make -C src/linux-7.2.3 O=$PWD/build-ko ARCH=arm64 LLVM=1 -j$(nproc) qcom/sm6115-xiaomi-lime.dtb
```

产物：
- `src/linux-7.2.3/drivers/input/touchscreen/novatek/novatek-nt36xxx-spi.ko`
- `build-ko/arch/arm64/boot/dts/qcom/sm6115-xiaomi-lime.dtb`
- 已复制到 `touch-out/`。

`KBUILD_MODPOST_WARN=1` 的原因：只做了 `modules_prepare`（没有完整 vmlinux/Module.symvers），
modpost 无法核对符号；实际符号已用 `scripts/check-ko-symbols.sh` 对照目标 `System.map` 验证（0 缺失）。
`MODULE_SIG_ALL` 关闭的原因：目标内核未开 `MODULE_SIG_FORCE`，未签名模块可以加载（会 taint 内核）。
也可以修改 build-ko 的符号表路径（完整编内核）来避免 modpost 警告。

---

## 5. 固件（已在工作区，父任务负责放到手机上）

- 文件：`fw-touch/nt33672d_xinli_novatek_ts_fw.bin`（139,264 B）
- 校验（已做）：按 vendor 规则搜索 4KB 边界 `NVT`/`MOD` → 第 32 页（131,072 字节处）；
  `FW_VER=0x0A, FW_VER_BAR=0xF5`，和 = `0xFF` ✓
- 目标位置：手机上 `/lib/firmware/nt33672d_xinli_novatek_ts_fw.bin`（与 DTS `firmware-name` 一致）
- `fw-touch/nt33672d_xinli_novatek_ts_mp.bin` 是工厂 MP 数据，**本驱动不使用**。
- **必须在加载模块之前**把固件放好，否则固件下载失败、触摸不可用。

---

## 6. 实机测试步骤（父 agent 在手机上执行；不要刷错分区）

### 6.1 需要先刷入带触摸节点的 DTB

触摸节点在 DTB 里，当前手机 boot 分区里的 boot.img 的 dtb 没有这个节点。用新 dtb 重打 boot.img
（r1 内核 + pmOS initramfs + 新 dtb，脚本已提供）：

```bash
cd /root/dsh/lime-port
ART=$(ls -d artifacts/*display-working | tail -1)
./scripts/make-pmos-bootimg.sh \
  "$ART/apks/linux-nura-qcom-sm61x5-7.2.3-r1.apk" \
  "$ART/boot/initramfs" \
  touch-out/sm6115-xiaomi-lime-touch.dtb \
  pmos-boot-touch.img
# 然后照常 scp + dd 到 /dev/sde49 + 重启（或 fastboot flash boot）
```

### 6.2 安装固件与模块

```bash
scp touch-out/novatek-nt36xxx-spi.ko \
    touch-out/nt33672d_xinli_novatek_ts_fw.bin user@172.16.42.1:/tmp/
ssh user@172.16.42.1 'echo 147147 | sudo -S sh -c "
  cp /tmp/nt33672d_xinli_novatek_ts_fw.bin /lib/firmware/
  ls -l /lib/firmware/nt33672d_xinli_novatek_ts_fw.bin
"'
```

注意：手机当前的显示是「blacklist msm + local.d 延迟加载」的方式；**先等 msm/panel 起来
（`/sys/class/drm/card*-DSI-1` 出现且 status=connected）再加载触摸模块**，这样 panel follower 能注册成功。
（当前 rootfs 的 `/etc/local.d/display.start` 在 ~38s 时加载 msm；可在其中追加
 `modprobe novatek-nt36xxx-spi`，但首次验证建议手动执行。）

### 6.3 加载并观察

```bash
ssh user@172.16.42.1 'echo 147147 | sudo -S sh -c "
  insmod /tmp/novatek-nt36xxx-spi.ko       # 或 read_skew=0 试另一套读偏移
  sleep 2
  dmesg | tail -40
"'
```

期望 dmesg 依次出现：
1. `This is NVT touch IC 0x... (mapid 2, hw_crc 1, trim addr 0x3F004)` ← 传输/trim OK；
2. `probe ok!`；
3. 面板 ready 后：`Touch IC fw loaded ok`（下载成功）；
4. 若失败：`request fw fail`（固件路径/权限）、`Firmware reset failed`（下载/CRC 失败）、
   `page select failed`/`read addr ... failed`（SPI 通信）。

验证 input 设备：

```bash
ssh user@172.16.42.1 'echo 147147 | sudo -S sh -c "
  grep -A6 -i novatek /proc/bus/input/devices
  ls -l /dev/input/by-path/ 2>/dev/null
  cat /sys/class/spi_master/spi*/spi*/modalias 2>/dev/null
"'
# 触摸测试（需 apk add evtest）：
#   sudo apk add evtest && sudo evtest /dev/input/eventX
```

### 6.4 失败时的排查顺序

1. **probe 根本没有**：`ls /sys/bus/spi/drivers/`、`dmesg | grep -i novatek`；
   检查新 DTB 是否真的进去了（`cat /proc/device-tree/soc@0/spi@4a88000/touchscreen@0/compatible`
   应输出 `novatek,nt36672a-spi`）。
2. **SPI 通信失败**（全 0/全 FF）：`insmod ... read_skew=0`；仍失败试降频（DTS 改 4800000 重打 dtb）；
   再检查 GPIO93/103、L9 供电、SPI2 引脚（qup_spi2_default）。
3. **trim 读不到但 SPI 正常**：可能 0x3F004/0x1F64E 都不对 → 用 vendor 的 1.8s 上电时序再对；
   或读 `0x3F004` 原始 7 字节打印值（驱动 dev_dbg，需 `dmesg -n 8` 或 dynamic debug）。
4. **probe OK 但固件下载失败**：检查固件文件、`FW_VER+VER_BAR`、hw_crc 路径（2 字节长度写）、
   必要时对照 vendor `nt36xxx_fw_update.c` 逐行比对（参考文件在 `refs-touch/v-fw_update.c`）。
5. **固件 OK 但 IRQ 无事件**：改 IRQ 触发极性（EDGE_FALLING/EDGE_RISING），或检查 `interrupts-extended`
   是否被 SPI core 正确解析（`cat /proc/interrupts | grep tlmm`）；也可能是 panel follower 未触发复位/上电。
6. **触摸坐标方向不对**：DTS 加 `touchscreen-swapped-x-y` / `touchscreen-inverted-x` / `-y`。

---

## 7. 已知未验证点 / 风险（按重要性）

1. **read_skew 2 vs 0**：vendor 协议说 2，社区实现说 0；已做成模块参数，实机两种都试。
2. **hw_crc=1 下载细节**：长度写 2 字节 + golden CRC 4 字节是按 vendor 源码对齐的，但 vendor 还有
   `nvt_check_fw_checksum()`/`nvt_read_bld_hw_crc()` 等校验步骤，本驱动沿用 99degree 简化的
   `check_reset_state` 流程；若下载后 `check_reset_state` 超时，需要对照 vendor 补校验步骤。
3. **vendor 14s 延迟**：当前通过 panel follower 或 14s 延迟实现；若面板加载更晚（我们的 local.d 方案
   在 ~38s），follower 方式会等 panel_prepared 事件，这是首选；手动 insmod 时建议在 panel 起来之后再 insmod。
4. **SPI CS clk delay**（vendor `spi-cs-clk-delay=200`）：mainline `spi-geni-qcom` 未实现该寄存器配置
   （只有宏定义无代码），若通信不稳可能需要补驱动或用更慢时钟。
5. **IRQ 极性**：vendor DT `0x2001` 低有效 vs 代码 EDGE_RISING 矛盾，未实测。
6. **MP/工厂数据、手势、proc 节点**：未移植（第一版只做能触摸）。
7. **面板变体**：本 DTS 只启用 Novatek 节点；若设备是 FT8719+Tianma 变体不会有触摸（正常）。

---

## 8. 后续（验证通过后）

1. 把驱动整理成上游风格（dt-bindings `novatek,nt36672a-spi`、MAINTAINERS、YAML schema）；
2. 给上游 lime-common DTS 系列补 `&spi2` 触摸节点（上游 lemon DTS 目前只开了 `&spi2` 没有子节点）；
3. 提交 linux-input 前把 read_skew 改成按 compatible/chip data 选择（vendor vs community），去掉模块参数；
4. 把 .ko + 固件纳入 pmOS 包（`firmware-xiaomi-lime` 增加触摸固件、device 包增加 modprobe 配置），
   避免每次手动 insmod。


---

## 9. v2 调试版（2026-11-22 16:00，针对实机 trim 检测失败）

### 9.1 实机现象与解读

lead 实测（r1 内核、新 DTB、spi0.0 绑定成功）：

```
novatek-nt36xxx-spi spi0.0: NVT touch IC hw not found i=6 list=13
novatek-nt36xxx-spi spi0.0: Failed to check chip version step(2), ret=-2
```

解读：`i=6 list=13` 表示**读回的 7 字节没有匹配任何真实 trim ID**，最终落到了 trim 表末尾的
全零掩码兜底项（list=13，mapid=0）。所以关键是拿到**原始读回字节**，v2 就是为此做的。
read_skew=0 和 2 结果一样，说明问题可能不在 2 字节偏移，而在更底层（供电/SPI 时序/CS/速度）。

### 9.2 v2 产物

```
touch-out/novatek-nt36xxx-spi-v2.ko
sha256 33b40db9b6f8556515d161ca8ed3e539f2219356e319b873dd24a3202c520cf6
vermagic: 7.2.3-sm61x5 SMP preempt mod_unload aarch64
符号核对：89 个未定义符号，目标 System.map 缺失 0 个
```

### 9.3 v2 模块参数（全部可在 insmod 时覆盖，默认值即当前行为）

| 参数 | 类型 | 默认 | 说明 |
|---|---|---|---|
| `dbg_dump` | int | 1 | 1=打印原始 SPI 读回字节/电源寄存器 dump |
| `read_skew` | int | 2 | 读数据偏移字节数（vendor=2，社区实现=0；可试 0/1/2/4） |
| `read_mode` | int | 0 | 0=`spi_write_then_read`(tx 1B addr + rx len+skew)；1=单次全双工 transfer（vendor CTP_SPI_READ 风格） |
| `spi_speed` | uint | 0 | 0=用 DT 的 `spi-max-frequency`（本 DTB=9600000）；否则覆盖为指定 Hz，如 1000000 / 4000000 |
| `spi_mode_bits` | uint | 0 | 额外 SPI mode 位（默认 SPI_MODE_0；如 3 = SPI_MODE_3） |
| `trim_addr_new` | uint | 0x3F004 | 主 trim/ID 读取地址（vendor 新地址） |
| `trim_addr_old` | uint | 0x1F64E | 回退 trim/ID 地址（vendor 旧地址） |
| `do_bootloader_reset` | int | 1 | trim 前是否写 SWRST_N8=0x69 进 bootloader |
| `reset_mode` | int | 0 | 0=硬件复位+ENG_RST；1=只 ENG_RST；2=只硬件复位 |
| `extra_regs` | charp | 空 | 逗号分隔的额外 regulator 名（如 `lcdb_ldo,lcdb_ncp`），按名字全局查找并 enable（调试用） |

v2 新增日志（每次 probe 都会打）：
- `SPI setup: max_speed_hz=… mode=0x… bits=8 chip_select=0 irq=… (speed from DT/overridden, read_skew=…, read_mode=…)`
- `gpio 'reset' …` / `gpio 'irq' …`（说明用了标准属性还是 legacy con_id，或不存在）
- `supply 'vdd': enabled=… voltage=…mV`；不存在的 supply 也会打印 `not present in DT`
- `hw reset: assert` / `hw reset: release`
- `power BOOT_RDY: addr=… ret=… data=…`、`power SWRST_N8 …`、`power ENG_RST …`
- `trim read: addr=0x3F004 ret=… len=7 data=…`（失败/成功都打；旧地址 0x1F64E 也会再试一轮）
- `trim match: list=… mapid=… hw_crc=… id=…` 或 `trim read at 0x… did not match any ID (raw=…)`

### 9.4 关于 SPI 频率的核对（lead 提到 0x007c9200）

我们 DTS 里写的是 `spi-max-frequency = <9600000>;`（`0x927C00`）。DTB 解包确认就是 `0x927c00`。
如果直接按小端读 4 字节 property（字节 00 92 7c 00）会得到 `0x007c9200`，那是字节序误读。
**以 v2 驱动打印的 `max_speed_hz` 为准**（SPI core 按大端正确解析，应为 9600000）。

### 9.5 DT 属性名对照（驱动实际请求 vs vendor 风格）

当前 DTB（已刷入）使用**标准属性名**，驱动按标准名请求：

| 功能 | 当前 DTB 属性 | 驱动请求方式 |
|---|---|---|
| 复位 | `reset-gpios = <&tlmm 103 GPIO_ACTIVE_LOW>` | `devm_gpiod_get_optional(dev,"reset",GPIOD_OUT_LOW)` |
| 中断 | `interrupts-extended = <&tlmm 93 IRQ_TYPE_EDGE_RISING>` | SPI core 解析为 `spi->irq`；也可退回 `irq-gpios`/`gpiod_to_irq` |
| 供电 | `vdd-supply = <&pm6125_l9a>` | `devm_regulator_get_optional(dev,"vdd")`，可选 |
| 固件 | `firmware-name = "nt33672d_xinli_novatek_ts_fw.bin"` | `request_firmware()` |
| 面板跟随 | `panel = <&panel>` | `devm_drm_panel_add_follower()` |

驱动 v2 还额外尝试 legacy con_id：`novatek,reset` → 属性 `novatek,reset-gpios`；`novatek,irq` → `novatek,irq-gpios`。
**vendor 的单数属性 `novatek,reset-gpio` / `novatek,irq-gpio` 无法被本内核直接消费**
（7.x 已删除 `of_get_named_gpio()` 等 legacy OF GPIO API；且旧属性 flags 语义不同）。
如果以后改用 vendor DTS，请在 DTS 层把它们翻译成标准 `reset-gpios` + `interrupts-extended`。

### 9.6 建议的实机测试矩阵（依次 insmod，每次看 dmesg）

> probe 失败会自动卸载模块，可直接换参数重试；成功则需 `rmmod novatek_nt36xxx_spi` 后再试下一组。

```bash
# 0) 先确认显示已起来（local.d 加载 msm 之后）：
ls /sys/class/drm/card*-DSI-1 && cat /sys/class/drm/card*-DSI-1/status

# 1) 默认（DT 速度 9.6M，read_skew=2，read_mode=0）
sudo insmod /tmp/novatek-nt36xxx-spi-v2.ko
sudo dmesg | tail -60

# 2) 偏移换成社区风格
sudo insmod /tmp/novatek-nt36xxx-spi-v2.ko read_skew=0
# 3) 全双工读 + 偏移 2
sudo insmod /tmp/novatek-nt36xxx-spi-v2.ko read_mode=1 read_skew=2
# 4) 全双工读 + 偏移 0
sudo insmod /tmp/novatek-nt36xxx-spi-v2.ko read_mode=1 read_skew=0
# 5) 降速
sudo insmod /tmp/novatek-nt36xxx-spi-v2.ko spi_speed=1000000
sudo insmod /tmp/novatek-nt36xxx-spi-v2.ko spi_speed=4000000
# 6) SPI mode 3
sudo insmod /tmp/novatek-nt36xxx-spi-v2.ko spi_mode_bits=3
# 7) 复位/启动时序
sudo insmod /tmp/novatek-nt36xxx-spi-v2.ko reset_mode=1
sudo insmod /tmp/novatek-nt36xxx-spi-v2.ko reset_mode=2
sudo insmod /tmp/novatek-nt36xxx-spi-v2.ko do_bootloader_reset=0
# 8) 额外电源（如果 mainline 能按名字找到 PMI632 LCDB 输出）
sudo insmod /tmp/novatek-nt36xxx-spi-v2.ko extra_regs=lcdb_ldo,lcdb_ncp
```

每组命中最关键的是看这些行（把整段 dmesg 发回来最稳）：

```
SPI setup: ...
power BOOT_RDY: addr=0x3F10D ret=? data=..
power SWRST_N8: addr=0x3F0FE ret=? data=..
power ENG_RST:  addr=0x7FFF80 ret=? data=..
trim read: addr=0x3F004 ret=? len=7 data=..
trim read: addr=0x1F64E ret=? len=7 data=..
```

### 9.7 判定树（看 dump 决定下一步）

| 现象 | 判断 | 下一步 |
|---|---|---|
| power/trim 的 `ret=0` 但 data 全是 `ff …` | 没回应/没供电/SPI 没到芯片 | 试 `extra_regs`、`spi_speed`、`read_mode`；查 L9 电压；考虑 PMI632 LCDB lab/ibb 建模 |
| data 全是 `00 …` | MISO 拉低（CS/时钟/供电/模式问题） | 试 `spi_mode_bits=3`、降速、检查 CS0 与 pinctrl |
| data 是乱码但 `ret=0` | 偏移/时序问题 | 试 `read_skew=0/1/2/4` × `read_mode=0/1` 组合 |
| data 像正常数据（如 `0a .. .. 72 66 03`） | 传输 OK，trim 表/掩码问题 | 把原始 hex 发回，我扩 trim 表或调整匹配 |
| trim 匹配成功但固件下载失败 | 进入下一阶段 | 发 dmesg 中 fw 下载相关行，我按 vendor `nvt_download_firmware_hw_crc` 补齐校验步骤 |

### 9.8 备注

- v2 的日志用 `dev_info`，量较大，但只在 probe 时打印，可接受。
- `extra_regs` 用 `regulator_get(NULL, name)` 全局按名查找，找不到只打日志；这只用于判断 LCDB 是否真是缺失项。
- `spi-max-frequency` 若以后要从 DT 改，改 DTS 后需重打 boot.img（dtb 在 boot 里）。


---

## 10. v3（2026-11-22 16:17）— 成功参数固化 + rmmod/reboot 修复

### 10.1 实机成功记录（v2 调试参数 + DTS pinctrl 修复）

lead 实测（r1 内核、新 DTB）：

- **SPI 总线 pinctrl 是根因**：在 lime DTS 里覆盖 `qup_spi2_default`（gpio6/7/71）并新增
  `qup_spi2_cs`（gpio80，function qup2），设置 `drive-strength = <8>` + `bias-disable`
  （原始继承值是 drive 2 + bias-pull-up），SLEEP 状态切回 gpio；SPI 立刻通了。
- 成功参数：**`trim_addr_new=0x1F64E` + `read_skew=0`**：
  ```
  trim read: addr=0x1F64E ret=0 len=7 data=ff 0a 00 00 72 66 03
  trim match: list=0 mapid=2 hw_crc=1 id=036672
  This is NVT touch IC 036672 (mapid 2, hw_crc 1, trim addr 0x1F64E)
  input: nt36xxx_spi_0 ... /input/input5
  probe ok!
  ```
  `/proc/bus/input/devices`：`Name="nt36xxx_spi_0"`，`Handlers=event3`，多点 ABS 齐全，
  IRQ 163（msm gpio93）已注册。
- 固件/模块已由 lead 持久化到手机（`/lib/modules/.../extra/`、`/etc/modprobe.d/novatek-touch.conf`、
  `/etc/local.d/touch.start`）。

### 10.2 v3 默认值（与实机验证参数一致）

| 参数 | v3 默认 | 说明 |
|---|---|---|
| `read_skew` | **0** | 实机验证值（v2 默认是 2） |
| `read_mode` | 0 | 已验证可用 |
| trim 读取顺序 | **0x1F64E（旧地址）→ 0x3F004** | 实机 0x1F64E 有效；0x3F004 作为回退 |
| `spi_speed` | 0 | 用 DT 的 9600000 Hz |
| `dbg_dump` | 1 | 仍保留原始 dump，便于回归调试 |

成功时额外打印 `TI=%06X` 与 `fw_ver`；hw_crc=1 时 fw info 页读不到只记 `dev_info` + 原始 dump，
不再当错误（触摸点解析不依赖它）。

### 10.3 rmmod / reboot 挂死修复（v3 核心改动）

v2 的问题：没有 `.remove`/`.shutdown`；下载 work 挂在 system_wq 上靠 `devm_delayed_work_autocancel`
取消；IRQ 回收路径会不断重新排队 work；rmmod 的 devres 清理（free_irq / cancel work）可能被仍在运行的
work 或持续触发的 IRQ 卡住，表现为 `refcount=-1`、load 飙升、reboot 卡在 device_shutdown。

v3 改动：

1. **私有 ordered workqueue**：`alloc_ordered_workqueue("nvt-ts-%s")` 替代 system_wq，
   去掉 `devm_delayed_work_autocancel`；所有 `schedule_delayed_work()` 改为
   `queue_delayed_work(ts->wq, ...)`，可确定性取消并 `destroy_workqueue()`。
2. **新增 `.remove`（`nt36xxx_remove`）**：置 SUSPEND|REMOVING →
   `disable_irq()`（同步等待 handler 结束）→ `cancel_delayed_work_sync()` →
   `destroy_workqueue()` → `mutex_destroy()`；input/IRQ/regulator 仍由 devres 在回调返回后释放。
3. **新增 `.shutdown`（`nt36xxx_shutdown`）**：置标志 → `disable_irq()` → `cancel_delayed_work_sync()`，
   只静默不释放资源，保证 reboot/poweroff 的 device_shutdown 不被卡住。
4. **IRQ handler**：入口检查 SUSPEND|REMOVING 直接返回；recover 路径先 mask IRQ 再排队 40s 工作，
   下载结束/失败后由 work 末尾统一 unmask（避免错误状态导致的 IRQ 风暴阻塞 rmmod）。
5. **PM regulator 操作改为 NULL 安全循环**（vdd 之外的可选 supply 不会崩）；work 在
   removing/suspend 时直接返回，失败重排也加了 removing 保护。
6. 新增导出：`nt36xxx_remove()` / `nt36xxx_shutdown()`（spi.c 里挂到 `.remove`/`.shutdown`）。

产物：`touch-out/novatek-nt36xxx-spi-v3.ko`
- sha256 `5bac31252d23b1d8fa2195ddada58526a09ae46479c92082dcb31070cecd64b0`
- vermagic：`7.2.3-sm61x5 SMP preempt mod_unload aarch64`
- 符号核对：90 个未定义符号，目标 System.map 缺失 0 个

### 10.4 实机验证步骤（lead）

```bash
# 1) 替换模块后测试 rmmod（先确保显示/panel 已起来）
scp touch-out/novatek-nt36xxx-spi-v3.ko user@172.16.42.1:/tmp/
ssh … 'sudo rmmod novatek_nt36xxx_spi 2>/dev/null; sudo insmod /tmp/novatek-nt36xxx-spi-v3.ko'
sleep 20
ssh … 'sudo dmesg | tail -40; lsmod | grep novatek'
# 2) rmmod 应该 <1s 返回：
time ssh … 'sudo rmmod novatek_nt36xxx_spi; echo RM_OK'
# 3) 反复 insmod/rmmod 3 次确认不卡
# 4) reboot 测试（rmmod 后 reboot -f 应能正常重启）
```

预期新增日志：`remove: start` → `remove: irq N disabled` → `remove: delayed work cancelled, wq destroyed` →
`remove: done`。若 rmmod 仍卡：把 `dmesg` 最后 80 行 + `cat /proc/$(pgrep -f rmmod)/stack` 发回。

### 10.5 DTS pinctrl 片段（当前树内实际内容，供 pmaports 打包）

```dts
&spi2 {
	status = "okay";

	pinctrl-names = "default", "sleep";
	pinctrl-0 = <&qup_spi2_default &qup_spi2_cs>;
	pinctrl-1 = <&qup_spi2_sleep &qup_spi2_cs_sleep>;

	touchscreen@0 {
		compatible = "novatek,nt36672a-spi";
		reg = <0>;
		spi-max-frequency = <9600000>;
		interrupts-extended = <&tlmm 93 IRQ_TYPE_EDGE_RISING>;
		reset-gpios = <&tlmm 103 GPIO_ACTIVE_LOW>;
		pinctrl-0 = <&ts_int_default &ts_reset_default>;
		pinctrl-names = "default";
		panel = <&panel>;
		vdd-supply = <&pm6125_l9a>;
		firmware-name = "nt33672d_xinli_novatek_ts_fw.bin";
		touchscreen-size-x = <1080>;
		touchscreen-size-y = <2340>;
		status = "okay";
	};
};

&tlmm {
	qup_spi2_default: qup-spi2-default-state {
		pins = "gpio6", "gpio7", "gpio71";
		function = "qup2";
		drive-strength = <8>;
		bias-disable;
	};
	qup_spi2_cs: qup-spi2-cs-state {
		pins = "gpio80";
		function = "qup2";
		drive-strength = <8>;
		bias-disable;
	};
	qup_spi2_sleep: qup-spi2-sleep-state {
		pins = "gpio6", "gpio7", "gpio71";
		function = "gpio";
		drive-strength = <2>;
		bias-disable;
	};
	qup_spi2_cs_sleep: qup-spi2-cs-sleep-state {
		pins = "gpio80";
		function = "gpio";
		drive-strength = <2>;
		bias-disable;
	};
	ts_int_default: ts-int-default-state {
		pins = "gpio93"; function = "gpio";
		drive-strength = <2>; bias-pull-up;
	};
	ts_reset_default: ts-reset-default-state {
		pins = "gpio103"; function = "gpio";
		drive-strength = <2>; bias-disable;
	};
};
```

注意（后续上游/pmaports 清理建议）：
- 当前树里 `qup_spi2_default` 这个 **label/节点名在 sm6115.dtsi 和 lime DTS 中重复**，
  dtc 会把节点合并（属性叠加，dtb 里同时出现 `bias-pull-up` 与 `bias-disable`）。
  实机可用，但更干净的写法是不要重定义 label，而是用属性覆盖：
  ```dts
  &qup_spi2_default {
      drive-strength = <8>;
      bias-disable;
  };
  ```
  并把 CS 单独拆成 `qup_spi2_cs` / 或直接用 sm6115.dtsi 已有的 4-pin `qup_spi2_default`
  （sm6115.dtsi 里它本来就包含 gpio80，只是 drive/bias 不同）。真正修复点是
  **drive-strength 8 + bias-disable**，不是"补上缺失的 CS 引脚"。
- 本仓库 DTB 已用当前 DTS 重建：`touch-out/sm6115-xiaomi-lime-touch.dtb`（63,380 B，
  sha256 `bab72d2b…`）；`scripts/build-touch-module.sh` 会连同模块一起重建 DTB，pmaports
  打包时直接同步 lime DTS 片段即可。


---

## 11. v4（2026-11-22 17:0x）— 触摸坐标错位修复（vendor 传输协议对齐）

### 11.1 实机现象（v2 模块，read_skew=0、trim_addr_new=0x1F64E）

触摸事件能上报，但**所有坐标都挤在 160~175、TA/PRESSURE 只有 255/1000**：

```
ABS_MT_SLOT=0, TRACKING_ID=103, POSITION_Y=170, TOUCH_MAJOR=31, BTN_TOUCH=1, PRESSURE=1000
ABS_MT_TRACKING_ID=-1, BTN_TOUCH=0
ABS_MT_SLOT=2, TRACKING_ID=106, POSITION_X=175, POSITION_Y=175, TOUCH_MAJOR=255, PRESSURE=255
```

trim 读回原始字节（read_skew=0）：`ff 0a 00 00 72 66 03`。
与 vendor ID 表 `0A FF FF 72 66 03` 比，**真实载荷从 offset=1 开始**（offset 0 是流水线垃圾 0xFF）。

### 11.2 根因：v2/v3 的 SPI 读传输不是 vendor 语义

查 vendor 源码（`refs-touch/v-nt36xxx.c`）：

```c
#define DUMMY_BYTES (1)
static inline int32_t spi_read_write(client, buf, len, NVTREAD) {
    ...
    t.len = len + DUMMY_BYTES;      /* 全双工：一次 transfer 拍 len+1 个字节 */
    t.tx_buf = xbuf;                /* xbuf = [addr&0x7f, 0, 0, ...] */
    t.rx_buf = rbuf;
    spi_sync(client, &m);
}
int32_t CTP_SPI_READ(client, buf, uint16_t len) {
    buf[0] = SPI_READ_MASK(buf[0]);
    spi_read_write(client, buf, len, NVTREAD);
    memcpy(buf + 1, rbuf + 2, len - 1);   /* ← 有效载荷在 rbuf[2..len] */
}
```

所以 vendor 的读语义是：
- **一次全双工 transfer**，长度 = 载荷字节数 + 2（`len = payload + 1`，rx 从 `rbuf[2]` 开始取）；
- 载荷的第一个字节不落在 `rbuf[0]`/`rbuf[1]`（这两个是流水线/dummy）。

而 v2/v3 的实现是 `spi_write_then_read(tx 1 字节地址, rx N+skew)`（两段式），
trim 在小长度读时载荷恰好从 `rx[1]` 开始，于是 **trim 匹配逻辑靠"跳过 buf[0]"（比较 `buf[i+1]`）
误打误撞通过**；但事件缓冲区是 65 字节的长读，两段式传输的流水线偏移与短读不同，
点数据缓冲区整体错位 → 解析出来全是状态字节（0xFF/0xF7 等）→ 坐标挤在 170 附近、压力被钳位。

### 11.3 v4 修复：传输层归一化为 vendor 语义（纯 payload）+ 所有读点对齐

1. **SPI 传输默认改为 vendor 全双工模式**：
   - `read_mode = 1`（默认）：一次 transfer，tx = `[addr & 0x7f, 0...]`，长度 = `val_size + read_skew`，
     rx 同样长度，**payload = rx[read_skew .. read_skew+val_size-1]**；
   - `read_skew = 2`（默认）：与 vendor `DUMMY_BYTES=1`、`rbuf[2]` 取载荷完全等价
     （N 字节载荷需要 N+2 个时钟）；
   - 备选：`read_mode=0 read_skew=1`（两段式传输，实机测得的载荷偏移为 1；probe 失败时可用）。
2. **读取归一化为"纯 payload"后，各调用点对齐**：
   - **trim/ID**：读 6 字节 payload（vendor `CTP_SPI_READ(...,7)` 返回 6 字节），
     比较 `buf[0..5]` ↔ `id[0..5]`（不再跳过 buf[0]）；打印 `TI=%02x%02x%02x`；
   - **事件上报**：读 65 字节 payload 到 `point[1..65]`（`point[0]=0` 作为占位），
     保持 vendor 的 `point[position=1+6i]` 6 字节/指解析不变；
   - **reset state**：状态字节改为 `buf[0]`（vendor 读 6 字节取 buf[1]，因为其 buf[0] 是地址）；
   - **fw info**：`fw_ver = val[0]`、`~fw_ver = val[1]`，校验 `val[0]+val[1]==0xFF`；
     hw_crc=1 读不到时继续（dev_info + raw dump）。
3. **原始事件缓冲 dump**（`dbg_dump=1`，当前默认）：
   - 每次 IRQ 读 65 字节后打印 `event buf: addr=0x21C00 ret=0 len=65 data=<前32字节hex>`；
   - 另外打印 `event decoded: status0=0x.. x0=.. y0=.. id0=..`（按当前解析算出的第一指）；
   - 前 20 次 IRQ 全部打印，之后每 200 次打印一次（防刷屏）；需要全量可把 `dbg_dump` 调大（>=2 时 reset state 也打印）。

### 11.4 v4 产物与默认参数

`touch-out/novatek-nt36xxx-spi-v4.ko`
- sha256 `ecedd6eb3e72ca0c5aab0362a376253190be73980b65f01e6f63c4453ff69af9`
- vermagic `7.2.3-sm61x5 SMP preempt mod_unload aarch64`；90 个符号 0 缺失

| 参数 | v4 默认 | 说明 |
|---|---|---|
| `read_mode` | **1** | vendor 全双工；probe 失败可试 0（两段式） |
| `read_skew` | **2** | vendor 模式丢弃 2 字节；`read_mode=0` 时试 1 |
| `trim_addr_old`/`new` | 0x1F64E / 0x3F004 | 先读 old（实机有效） |
| `dbg_dump` | 1 | 事件原始 dump（前 20 次 IRQ + 每 200 次） |
| 其它 | 同 v3 | `spi_speed`、`spi_mode_bits`、`reset_mode`、`do_bootloader_reset`、`extra_regs` |

### 11.5 实机验证步骤

```bash
# 替换 v4（模块内部名相同，先 rmmod 旧模块）
ssh … 'sudo rmmod novatek_nt36xxx_spi 2>/dev/null; sudo insmod /tmp/novatek-nt36xxx-spi-v4.ko'
# 看 probe 是否仍成功 + 事件原始 dump：
ssh … 'sudo dmesg | tail -60'
# 在屏幕上划动，观察：
# 1) dmesg 中 event buf 前 32 字节；
# 2) evtest 的 ABS_MT_POSITION_X/Y 是否随手指位置变化、范围 0..1079 / 0..2339；
# 3) 如果 probe 失败（trim 不匹配），回退组合：
ssh … 'sudo rmmod novatek_nt36xxx_spi; sudo insmod /tmp/novatek-nt36xxx-spi-v4.ko read_mode=0 read_skew=1'
```

预期：
- `trim read ... data=0a ?? ?? 72 66 03`（前两字节为 0x00 属正常，mask 忽略）→ `This is NVT touch IC (TI=...`；
- `event buf: addr=0x21C00 ret=0 len=65 data=<…>`，其中第一字节（point[1]）应为 0x01/0x02 结尾的手指状态，
  后面 x/y 高字节随手指移动明显变化；
- 坐标正确后，若方向不对（X/Y 互换或镜像），在 DTS 触摸节点加 `touchscreen-swapped-x-y` /
  `touchscreen-inverted-x` / `touchscreen-inverted-y` 后重打 DTB（驱动已调用
  `touchscreen_parse_properties()`，会自动应用这些属性）。

### 11.6 如果 v4 仍错位，请回传

1. `dmesg | grep -E 'trim read|trim match|event buf|event decoded' | tail -40`（原始 hex 是判断依据）；
2. 手指固定在屏幕**左上/右下**两个位置时各一条 `event buf` 的 65 字节完整 dump（可以 `dmesg` 里抓）；
3. `evtest` 中同一时间的 ABS_MT 数值。

有了真实 65 字节 payload 就能确定 per-finger 字节序（status/xh/yh/xyl/weight/pressure）
是否需要再换版本（例如 payload 起点 1 或 2、或 12bit 打包高低半字节顺序）。


---

## 12. v5（2026-11-22 17:0x）— 修复固件下载 Oops，按 vendor 流程重写 hw_crc=1 下载

### 12.1 实机 Oops 与根因

v4 默认参数下实机 Oops：

```
Workqueue: nvt-ts-spi0.0 nt36xxx_download_firmware [novatek_nt36xxx_spi]
Internal error: Oops: 0000000096000007 [#1] SMP
pc : nt36xxx_download_firmware+0x15c/0xe58
Call trace: nt36xxx_download_firmware (P) → process_scheduled_works → worker_thread
```

之前 trim/probe/input 都正常，说明 SPI 传输没问题，**崩溃点在固件下载 work 内**。

根因（代码审查确认）：`_nt36xxx_boot_prepare_firmware()` 里有 **use-after-free**：

```c
ts->fw_entry.data = data = kmemdup(fw_entry->data, fw_entry->size, GFP_KERNEL | GFP_DMA);
release_firmware(fw_entry);                       /* fw_entry 结构/数据被释放 */
...
ts->fw_entry.size = fw_entry->size;               /* ← 释放后读 size（UAF） */
WARN(ts->fw_entry.data[0] != fw_entry->data[0], ...);  /* ← 释放后解引用 data（UAF → NULL deref） */
```

`request_firmware()` 在 pmOS 上直接走文件系统路径（无 usermode helper 缓存），
`release_firmware()` 立即 kfree；随后解引用 `fw_entry->data` 触发 NULL/garbage 访问 → Oops。
崩溃发生在 **work 持有 `ts->lock` 期间**，worker 线程死亡后互斥锁永不释放，
所以之后 `rmmod` 卡死（refcount=-1）、reboot 也卡——v3 的 remove/shutdown 修复无法绕过已死的锁持有者。
IC 因此一直停在 bootloader 模式，事件缓冲区里全是 bootloader 垃圾（`02 0a 0a ff ff ...`），
IRQ 3.3s 一次是 bootloader 周期中断 → 上报的全是假数据。

### 12.2 v5 修复内容

1. **修复 UAF（关键）**：在 `release_firmware()` 之前缓存 `fw_size` 和首字节；删除释放后的 WARN；
   release 放到最后；所有对固件数据的访问都在 release 前完成。下载 work 不会再崩。
2. **解析器加固**：`nvt_bin_header_parser()` 增加：
   - fwsize/数据指针合法性、header size 范围（`0x30..fwsize`）；
   - info/overlay section 读取前做 `pos + 16 <= fwsize` 检查；
   - partition 数量范围 1..32、`bin_map` 非空检查；
   - 每个分区 `bin_addr + size <= fwsize` 检查；
   - 分区表用 `dev_info` 打印（SRAM/BIN/SIZE/CRC）。
3. **按 vendor `nvt_download_firmware_hw_crc()` 重写下载流程**（顺序与寄存器完全对齐）：
   1. `nvt_bootloader_reset()`（写 SWRST_N8=0x69，msleep 35，SPI_RD_FAST=0）；
   2. 对每个非空分区，按 `fw_chunk`（默认 63KB）分块写 SRAM：
      写 `size+1` 字节，起始 BIN 偏移 `bin_addr`，目标 `sram_addr`（每块都重新选页）；
   3. `nvt_set_bld_hw_crc()`：ILM/DLM 分别写 DES(3B) / LENGTH（hw_crc==1 写 2B，hw_crc>1 写 3B）/
      G_CHECKSUM(4B)，并回读打印；
   4. `nvt_bld_crc_enable()`：读 BLD_CRC_EN，置 bit7，写回，打印；
   5. `nvt_fw_crc_enable()`：写 `EVENT_BUF|RESET_COMPLETE=0x00`，再写 `EVENT_BUF|HOST_CMD=0xAE`；
   6. `nvt_boot_ready()`：写 `BOOT_RDY=0x01`，延时；
   7. `nvt_check_fw_reset_state(RESET_STATE_INIT)`：轮询 `EVENT_BUF|RESET_COMPLETE` 直到状态 `0xa0..0xaf`；
   8. 读 `EVENT_BUF|FWINFO` 16 字节并打印（`fw_ver + ~fw_ver == 0xFF` 时打印 fw_ver，否则仅提示继续）；
   9. 任一步失败则重试，最多 `fw_retry_max`（默认 3）次；全部失败打印详细错误并置
      `DOWNLOAD_FAILED`，**不再每 4s 重排**（避免刷屏/反复写寄存器）。
4. **详细日志**：
   - 固件大小、首 8 字节、NVT/MOD 标记位置、FW_VER/FW_VER_BAR；
   - 分区表（每个分区 SRAM/BIN/SIZE/CRC）；
   - 下载前/BOOT_RDY 后/成功后三次 `fw state` dump（BOOT_RDY、RESET_COMPLETE、FWINFO 原始 hex）；
   - 每一步寄存器写入与回读值（BLD_CRC_EN、LEN/GCRC 回读、HOST_CMD 等）。
5. **work 路径简化**：不再在下载前重复 `engine reset + chip_version_init`（vendor 也不做；
   probe 已完成识别，mmap 已就绪），减少一次崩溃/时序风险；保留：
   - 下载期间 `disable_irq_nosync()`/`enable_irq()`；
   - panel follower / pm_runtime 兼容；
   - 失败/成功/removing/suspend 的状态守卫。
6. **保留**：v3 的 remove/shutdown（私有 workqueue + 先 disable_irq 再 cancel + destroy）、
   v4 的 vendor 读协议（`read_mode=1`、`read_skew=2`，纯 payload + 事件 dump）。

### 12.3 v5 产物与新增参数

`touch-out/novatek-nt36xxx-spi-v5.ko`
- sha256 `76d19a414a3bff9439541a834acfbd3ac9f7919b865821f8e06c748a8194a9a9`
- vermagic `7.2.3-sm61x5 SMP preempt mod_unload aarch64`；符号核对 0 缺失

新增/相关参数：

| 参数 | 默认 | 说明 |
|---|---|---|
| `fw_chunk` | 64512 (63KB) | 每次 SRAM 写块大小；SPI/DMA 异常时改小：`fw_chunk=16384` 或 `4096` |
| `fw_retry_max` | 3 | 下载尝试次数（每次完整 bootloader reset + 重写） |
| `dbg_dump` | 1 | 保留事件/寄存器 dump |
| 其它 | 同 v4 | `read_mode=1`、`read_skew=2`、trim 地址顺序 0x1F64E→0x3F004 等 |

### 12.4 实机测试（lead）

> 先重启/强制断电清理 v4 崩溃后的状态（workqueue 里已死线程 + 被持有的 mutex），再装 v5。

```bash
# 1) 替换模块（内部名相同，先 rmmod 旧的；崩溃状态下可能要先重启）
ssh … 'sudo rmmod novatek_nt36xxx_spi 2>/dev/null; sudo insmod /tmp/novatek-nt36xxx-spi-v5.ko'
# 2) 等待 10~20s 看固件下载日志
ssh … 'sudo dmesg | tail -120'
# 3) 期望看到（顺序）：
#    firmware <name>: 139264 bytes
#    firmware: marker at 0x20000 (write size 0x20000)
#    firmware: FW_VER=0x0A FW_VER_BAR=0xF5
#    fw part[0] ILM:  sram=... bin=... size=...
#    fw part[1] DLM:  ...
#    fw part[N] Info-...: ...
#    fw download start: ... attempts=3
#    --- fw download attempt 1/3 ---
#    fw part[..] programmed ...
#    bld hw crc ILM/DLM ...
#    BLD_CRC_EN=0x80
#    FW_CRC enabled (EVENT_BUF|HOST_CMD=0xAE)
#    BOOT_RDY bit set, waiting for firmware init
#    fw reset state INIT reached
#    fw_ver=0x0A (info page valid)
#    firmware download OK on attempt 1
# 4) 若失败：看是 fw write / bld crc / reset state 哪一步；常用调整：
#    fw_chunk=16384（或 4096）；fw_retry_max=5
# 5) 成功后触摸应该出现真实坐标；再验证 rmmod 是否 <1s，最后 reboot。
```

如果 v5 仍失败，请回传**完整 dmesg（从 `insmod` 前到失败后全部）**，重点是
`fw part[...]`、`bld hw crc`、`BOOT_RDY`/`RESET_COMPLETE`/`FWINFO` 的原始 hex，
以及失败位置（write/CRC/reset state）。这些日志足以判断是 SPI 写、寄存器序列还是 IC 状态问题。


---

## 13. v6（2026-11-22 17:3x）— 读路径对齐调试版（per-class 读偏移 + 原始 tx/rx dump + SRAM 回读校验）

### 13.1 实机两个关键实验（lead）

| 实验 | 配置 | 结果 |
|---|---|---|
| A | v5 默认 `read_mode=1 read_skew=2`（全局） | trim 读 OK（`0a 00 00 72 66 03`）；**寄存器读全是垃圾**：BOOT_RDY=0x04、RESET_COMPLETE=`00 01 01 01 00 10`、FWINFO=`32 59 ff…`、bld len 回读 `ff ff ff` |
| B | v5 `read_mode=0 read_skew=1`（全局） | **BOOT_RDY=0x00（正常）** → 寄存器类读对齐；但 trim 读全 0 → probe 失败 |

结论：**payload 起始偏移不是全局常量，与读长度/传输方式有关**。trim（6 字节）在 `mode=1, skew=2` 下对齐，
1 字节寄存器读在 `mode=0, skew=1` 下对齐 —— 两种模式各对一半，说明必须**按用途分开配置读参数**；
v5 的 BLD 寄存器回读不匹配很可能只是这个读对齐问题的症状（写可能没问题）。

### 13.2 v6 改动

1. **通用读函数 + per-class 参数**（`nt36xxx_spi_read_addr(dev, addr, buf, len, mode, skew, tag)`）：
   - `mode`：0 = `spi_write_then_read`（tx 1 字节地址，随后 rx）；1 = 单次全双工（tx=[addr,0...]）；
   - `skew`：从 rx 流里丢弃的前导字节数，payload 从 `rx[skew]` 开始；
   - **寄存器类**（regmap 所有普通读写，含 BOOT_RDY/RESET_COMPLETE/BLD 回读）：用 `read_mode`/`read_skew`，
     默认 **0 / 1**（实验 B 验证值）；
   - **trim 类**：用 `trim_mode`/`trim_skew`，默认 **1 / 2**（实验 A 验证值）；
   - **事件类**：用 `event_mode`/`event_skew`，默认 **-1**（继承寄存器类，即 0/1；可单独覆盖）。
2. **原始 tx/rx dump**（`dbg_dump=1` 时，前 40 次 + 之后每 500 次；`dump_limit` 内部常量）：
   ```
   [trim]  addr=0x1F64E mode=1 skew=2 tx=8 rx=8 ret=0 rx=00 00 0a 0a 00 00 72 66 03 ... payload=0a 00 00 72 66 03
   [reg]   addr=0x3F10D mode=0 skew=1 tx=1 rx=2 ret=0 rx=.. .. payload=..
   [event] addr=0x21C00 mode=0 skew=1 tx=1 rx=66 ret=0 rx=.. ... payload=..
   [write] addr=0x3F118 page=ff 07 e2 len=3 first=98 9f 23
   ```
   一次 dump 就能看出 payload 到底从 rx 第几个字节开始。
3. **写帧 dump**：每次寄存器写打印 page-select 三字节 + 写入首字节（含 `addr|0x80` 掩码），用于核对写路径帧格式。
4. **SRAM 回读校验**（`sram_verify=1` 默认）：每个分区写完后从 SRAM 读回前 32 字节，与 fw bin 对比：
   ```
   sram verify ILM @0x00000 n=32 ret=0 bad=0 read=... expect=...
   ```
   若 `bad=0` → SPI 大块写路径正确，问题只在 BLD/CRC/启动序列；若 `bad>0` → 写路径（分块/页选择）需要继续修。
5. 保留 v5：UAF 修复、vendor 对齐下载流程、重试/失败停止、fw 状态 dump；保留 v3 remove/shutdown。

### 13.3 v6 默认参数（重要）

| 参数 | 默认 | 说明 |
|---|---|---|
| `read_mode` / `read_skew` | **0 / 1** | 寄存器类（实机 B 验证） |
| `trim_mode` / `trim_skew` | **1 / 2** | trim 类（实机 A 验证） |
| `event_mode` / `event_skew` | -1 / -1 | 继承寄存器类；事件读不对时可单独试 `event_mode=1 event_skew=2` 等 |
| `dbg_dump` | 1 | dump 开关 |
| `sram_verify` | 1 | SRAM 回读校验 |
| 其它 | 同 v5 | `fw_chunk=63KB`、`fw_retry_max=3`、`read_mode` 等 |

`touch-out/novatek-nt36xxx-spi-v6.ko`
- sha256 `33cb360fa7983c2682c502c5c5b6baf49634b34fc50317e3e73015cda26bafe8`
- vermagic `7.2.3-sm61x5 SMP preempt mod_unload aarch64`；符号 0 缺失

### 13.4 实机测试（lead）

```bash
ssh … 'sudo rmmod novatek_nt36xxx_spi 2>/dev/null; sudo insmod /tmp/novatek-nt36xxx-spi-v6.ko'
sleep 15
ssh … 'sudo dmesg | grep -E "\[(trim|reg|event|write)\]|sram verify|bld |BOOT_RDY|RESET_COMPLETE|FWINFO|fw part|attempt|fw_ver|OK"'
```

重点回传：
1. `[trim]` 一行的 **完整 rx 前 10 字节**（确认 payload 起点）；
2. `[reg]` 中 BOOT_RDY(0x3F10D)、BLD_CRC_EN(0x3F30E) 两行的 rx；
3. `[event]` 一行（65 字节 payload 的前 10 字节）；
4. `sram verify ILM/DLM ... bad=? read=... expect=...`；
5. `bld len reg` / `bld crc reg` 回读（若写路径 OK，应分别回读 `9f 23 01`（或 hw_crc=1 的 `9f 23`）与 `b9 10 45 41`）；
6. 最终 attempt 结果。

如果 v6 直接成功（REG 读对齐后 RESET_COMPLETE 检查通过），请把完整 dmesg 发一份；
如果仍失败，把上面 6 类日志发回，我按真实 rx 偏移确定 per-class 参数并出 v7。

### 13.5 备注

- 本次实验也说明：BOOT_RDY 写 1 后回读 0x04 / BLD 回读静态不变，**很可能只是读错位**；
  v6 的 `sram verify` 能独立回答"写到底有没有生效"。
- 若 `event` 读在对齐后仍解析错位，用 `event_mode/event_skew` 两个参数在手机上直接矩阵测试，
  例如 `event_mode=1 event_skew=2`、`event_mode=0 event_skew=0/1/2`，不用重新编译。


---

## 14. v9（2026-11-22 17:2x）— 写读自检版：vendor 对比结论 + SRAM pattern 自检

### 14.1 当前实机状态（v6/v8 两轮实验）

- 固件解析、分区写调用全部 OK；但 **SRAM 回读 bad=32（全错）**，fw 启动不了（RESET_COMPLETE 状态不达 INIT）。
- 所有读配置（mode0/1 × skew1/2 等）SRAM 回读都 bad=32；
  v5、v6 两次独立运行读到**同一段** ILM 内容：
  `31 61 d6 cd 08 56 41 b5 3a 6e e2 fd 88 a4 94 8f 00 09 fc a7 ...`
  （期望是 fw bin ILM 开头 `48 00 01 ea 40 00 00 09 ...`）→ 要么写没落地，要么读的是错误位置。
- 不同读配置下 BOOT_RDY 读值不同（04/04/00/ff），说明至少 1 字节读对配置敏感。

### 14.2 vendor 读/写帧对比结论（本次核对 `refs-touch/v-nt36xxx.c`、`v-fw_update.c`）

| 项目 | vendor 实现 | 与我们的实现 |
|---|---|---|
| 读 transfer 长度 | `CTP_SPI_READ(buf,len)`：`t.len = len + DUMMY_BYTES(=1)`，即 **payload = len-1 字节**，总拍数 = payload+2 | mode1/skew2 等价（N payload 拍 N+2，payload=rx[2..]） |
| 读 tx[0] | `SPI_READ_MASK(buf[0]) = addr & 0x7F`（**不是** |0x80） | 我们发 `addr & 0x7f` ✓ |
| 写 page 选择 | `nvt_set_page`: `[0xFF, (addr>>15)&0xFF, (addr>>7)&0xFF]` | 一致 ✓ |
| 写数据帧 | `CTP_SPI_WRITE(buf,len)`：buf[0] = `addr&0x7F` 再 `SPI_WRITE_MASK` → `addr|0x80`，后接数据 | 一致 ✓ |
| 写 chunk | `nvt_write_sram`: 每 chunk 重新 `nvt_set_page`，写 `size+1` 字节（**末尾多 1 字节**） | 一致（我们 chunk 里由 regmap 写重建 page；`size+1` ✓） |
| bootloader reset | 写 `SWRST_N8=0x69` → msleep → 写 `SPI_RD_FAST=0` | 一致（v9 起加了写入日志/返回值检查 ✓） |
| fw crc enable | `EVENT_BUF|RESET_COMPLETE=0`、`EVENT_BUF|HOST_CMD=0xAE` | 一致 ✓（v5 起） |
| boot ready | `BOOT_RDY=1` → mdelay(5)；hw_crc!=0 时不再写 0 | 一致 ✓（v5 起） |

→ 帧格式层面我们与 vendor 等价；问题更可能在**写是否真正落到 IC**，或**读地址/状态机**（例如 IC 并未真正进入 bootloader，或 SPI_RD_FAST/延时导致读回错位）。

### 14.3 v9 selftest：一锤定音的写读自检

`selftest=1`（默认）时，固件下载前自动执行：

1. 打印 bootloader reset 的两次写（SWRST=0x69、SPI_RD_FAST=0）及返回值；
2. 用两种读配置（m0s1 / m1s2）dump `BOOT_RDY / SWRST_N8 / SPI_RD_FAST / ENG_RST`；
3. 向 scratch SRAM（`selftest_addr`，默认 **0x2F000**，不在任何 fw 分区内）写 16 字节 pattern
   `A5 5A C3 3C 11 22 33 44 55 66 77 88 99 AA BB CC`；
4. **三种写帧模式**各写一次（每次都跟完整读矩阵）：
   - `wmode=0`：page select 与 payload 分两次 `spi_write`（= 正常 regmap 写路径）；
   - `wmode=1`：page select + payload 在**同一个 spi_message 内**（CS 保持低）；
   - `wmode=2`：page select + payload 合并为**一次 spi_write**；
5. 每次写后按 **mode 0/1 × skew 0/1/2/3 共 8 种读配置**读回，打印：
   `selftest[after-wmodeN] addr=... rmode=.. skew=.. ret=.. bad=../16 data=<16B hex>`
6. 再用 **regmap_bulk_write/regmap_raw_read**（= 固件写实际路径）复测一遍并打印。

判定：
- 某个 `wmode` 写后 `bad=0` → 写路径 OK，用该 wmode 作为后续固件写实现即可，问题在下载序列之外的读/状态机；
- 所有 wmode 都 `bad=16` 且 `data` 与 pattern 无关 → 写没有落地（或读到别的地址）；
- `before-write` 就出现 pattern → 读函数在撒谎（地址/偏移错）；
- 读回的 16 字节里能看到 pattern 的片段但位置偏移 → 从 `data` 反推 payload 起点，再定读参数。

### 14.4 参数与产物

`touch-out/novatek-nt36xxx-spi-v9.ko`
- sha256 `902a7748957e3e78496a74882aa2cf1fec67f92d623e8ca520c6183638bed0a0`
- vermagic `7.2.3-sm61x5 SMP preempt mod_unload aarch64`；符号 0 缺失

| 参数 | 默认 | 说明 |
|---|---|---|
| `selftest` | **1** | 下载前跑 pattern 写读自检 |
| `selftest_only` | **1** | 自检完就停（不下载固件），`selftest_only=0` 才继续 |
| `selftest_addr` | 0x2F000 | scratch SRAM 地址（如需换安全地址可改） |
| `fw_chunk` | 64512 | 固件写块大小；怀疑 page/CS 时可 `fw_chunk=4096`（每 4KB 重设 page） |
| 其它 | 同 v6 | `read_mode/read_skew`（reg 类，默认 0/1）、`trim_mode/trim_skew`（默认 1/2）等 |

### 14.5 实机测试（lead）

```bash
# 第一轮：只跑自检（默认 selftest=1 selftest_only=1）
ssh … 'sudo rmmod novatek_nt36xxx_spi 2>/dev/null; sudo insmod /tmp/novatek-nt36xxx-spi-v9.ko'
sleep 8
ssh … 'sudo dmesg | grep -E "SELFTEST|selftest|stread|streg|\[wtest\]|bootloader reset|\[write\]|regmap" | tail -120'
```

把这整段发我即可。若想同时试固件下载：`insmod … selftest_only=0`（自检会先跑，随后进入下载）。

### 14.6 下一步（基于 selftest 结果的预案）

- 若 `wmode=1` 或 `wmode=2` 能写进（bad=0）：v10 把固件写改为该帧模式（chunk 内保持 CS），并重测 SRAM 回读与下载；
- 若三种都写不进：说明 IC 未接受写（可能不在 bootloader/写保护），v10 会尝试
  `reset_mode` 组合（先硬件 reset 再 bootloader reset）、进 bootloader 后读状态对比、以及
  `fw_chunk=4096` 分块 + 每块 page 重设；
- 若读回 pattern 出现在 data 的其他偏移：直接按该偏移固定 per-class 读参数。


---

## 15. v10（2026-11-22 17:4x）— 修复 v9 的 SPI_RD_FAST 误写（v9 自检没跑起来的原因）

### 15.1 v9 实机失败与重要发现

v9 在 probe 的 bootloader reset 里写了 `SPI_RD_FAST(0x3F310)=0`（与 vendor 一致），结果：

```
[write] addr=0x3F310 page=ff 07 e6 len=4 first=90 00        <- 写入成功返回0
bootloader reset: SPI_RD_FAST(0x3F310)=0 ret=0
[trim] addr=0x1F64E mode=1 skew=2 rx=00 00 00 00 00 00 00 00 payload=00 00 00 00 00 00
trim read: data=00 00 ... -> probe failed (-2)
```

- 写完 SPI_RD_FAST=0 后 **所有读变 0**，rmmod/insmod 不恢复，**必须整机断电**才恢复；
- 说明 **我们的读帧（mode1/skew2 ≈ vendor CTP_SPI_READ，payload=rx[2]）依赖 SPI_RD_FAST 保持芯片默认值**；
  vendor 能写它是因为 vendor 自己的读实现配套（可能 fast-read 路径/时序不同）。
- **另一个关键推论：这次写确实改变了 IC 行为 → 我们的 SPI 写路径是生效的！**
  之前 SRAM 回读全错（bad=32）更可能是**读对齐/读地址**问题，而不是写没落地。

### 15.2 v10 改动

1. bootloader reset 里的 `SPI_RD_FAST=0` 写入改为**参数控制**：
   `spi_rd_fast_disable`（默认 **0** = 不写，日志打印 "skipped"；=1 才复现 vendor 行为）。
   默认流程只写 `SWRST_N8=0x69`（probe/trim 已证明该写入安全）。
2. `selftest_only` 默认改为 **0**：insmod 后先跑自检，然后继续走固件下载（想只跑自检传 `selftest_only=1`）。
3. 其它保持 v9：selftest（pattern 写 0x2F000、3 种写帧、8 种读配置、regmap 复测）、per-class 读参数、
   SRAM 回读校验、fw 下载 vendor 流程、remove/shutdown。

### 15.3 产物

`touch-out/novatek-nt36xxx-spi-v10.ko`
- sha256 `1fd8921fd756a025081927524252a2ddba60eb030984eaa76a5ac812be0e7421`
- vermagic `7.2.3-sm61x5 SMP preempt mod_unload aarch64`；符号 0 缺失

### 15.4 实机测试（手机已断电重启恢复后）

```bash
ssh … 'sudo insmod /tmp/novatek-nt36xxx-spi-v10.ko'          # 默认 selftest=1 selftest_only=0
sleep 15
ssh … 'sudo dmesg | grep -E "bootloader reset|SELFTEST|selftest|stread|streg|\[wtest\]|\[write\]|sram verify|fw part|bld |BOOT_RDY|RESET_COMPLETE|FWINFO|attempt|OK|FAILED" | tail -220'
```

重点看：
1. `bootloader reset: SPI_RD_FAST write skipped`（确认默认不再误写）；
2. `selftest[before-write] ... data=...`（写之前是否"读到"pattern → 读函数是否在撒谎）；
3. `selftest[after-wmode0/1/2] ... bad=?/16 data=<16B>` × 8 种读配置：
   - 某 wmode 后某配置 `bad=0` → 该写帧+读配置正确，v11 直接用；
   - data 里出现 pattern 片段但位置不对 → 记录偏移，定 per-class 读参数；
   - 全部 bad=16 且 data 与 pattern 无关 → 写没落到该地址（再查地址/分区页选择）；
4. `sram verify ILM/DLM ... bad=? read=... expect=...`（固件写路径）；
5. 最终 attempt 结果与 `RESET_COMPLETE`/`FWINFO` 原始值。

### 15.5 预案

- 若 scratch pattern 能正确读写（某 wmode + 读配置 bad=0），但固件写后 SRAM 仍 bad：
  说明**大块写（63KB）有问题**（CS/页跨界/DMA），把 `fw_chunk=4096` 或 `16384` 再测；
- 若小 pattern 都写不进：v11 试 wmode1/2 作为固件写帧，并尝试每次写前重新硬件 reset + bootloader reset；
- 若读回 pattern 出现在 data 的固定偏移：直接固定读参数，问题即解。


---

## 16. v11（2026-11-22 17:5x）— "固定流"分析与 page-select 编码实验

### 16.1 v10 自检的核心异常（lead 实测，`selftest_only=1 do_bootloader_reset=0`）

1. **trim 地址 0x1F64E 的 16 字节读正常**，且能按 skew 平移看到 ID：
   `rmode=0 skew=0 → ff 0a 00 00 72 66 03 ff…`；skew=1 → `0a 00 00 72 66 03 ff…`
2. **其它地址全部返回同一段"固定流"**，与地址无关：
   - 0x2F000 / 0x10000 / 0x00000 / 0x3F10D 读回的字节序列相同（只是随 skew 平移）；
   - 例：0x2F000 skew0 = `ff ff ff ff ff ff ff ff a0 04 a7 87 98 ff ff a1`；
     skew1 = `87 98 ff ff ff ff ff 0f f0 10 24 04 38 09 24 0e`；
     skew3 = `24 0e 0a 00 01 01 01 00 10 ff ff ff ff ff 32 59`。
3. 写 pattern 后所有 wmode/读配置 `bad=16/16`；自检几轮后 trim 也读 0（需断电恢复）。
4. 降速（1/4MHz）、改 `spi_mode_bits=3` 结果完全一样 → **不是信号完整性问题，而是寻址/协议问题**。

**重要交叉验证**：这段"固定流"里的片段正是我们之前读到的"寄存器值"：
`a7 87 98`（曾被当作 DLM len）、`0f f0 10 24`（G_DLM crc）、`32 59`（FWINFO）、
`00 01 01 01 00 10`（RESET_COMPLETE）、`0x04`（BOOT_RDY）—— 都是同一段流被不同偏移切出来的。
→ **此前所有"BLD 回读不匹配 / hw_crc 序列异常 / BOOT_RDY 异常"结论都只是寻址失败的症状**，
读帧本身（mode1/skew2 + trim 能读对）是好的；问题在 **xdata page select / 地址解码**。

### 16.2 对"固定流"的假设（v11 实验目标）

- **H1**：page select 对 `(addr>>15)!=0x03` 的地址不被接受（高位地址 bank 需要别的命令/编码）；
- **H2**：page select 的 0xFF 命令与参数必须分开发（或顺序/字节含义不同）；
- **H3**：page select 实际从未生效，IC 只是从某个内部指针顺序流式返回（读到 data 会推进指针），
  所以不同地址读到同一段流；trim 因为刚好在流起点附近才"看起来正确"；
- **H4**（数学核对）：0x1F64E 用 `[>>15,>>7]` = `[03,EC]+4E`，用 `[>>16,>>8]` = `[01,F6]+4E`，
  两者不同却能读对 → 当前编码对 0x1F64E 有效，但不代表对高位地址有效；
  需要用 0x2F000/0x3F118 等地址做对照实验才能确定正确编码。

### 16.3 v11 selftest（默认只读，避免再污染 IC）

`selftest=1`（默认）时自动执行：

1. **地址扫描**（read-only）：对 `0x1F64E, 0x21C00, 0x21C78, 0x3F10D, 0x3F118, 0x2F000, 0x00000`
   × 8 种读配置（mode 0/1 × skew 0..3）各读 8 字节，打印：
   ```
   [stread] addr=0x... mode=.. skew=.. rx=<raw 前10字节> payload=<8B>
   stread addr=0x... rmode=.. skew=.. ret=.. payload=<8B>
   ```
   → 直接验证"除 trim 外是否同一段固定流"。
2. **page_mode 扫描**：对 `page_mode=0/1/2` 三种编码，分别读 `0x1F64E / 0x2F000 / 0x21C00`
   （mode1/skew2 与 mode0/skew1 各一次），打印 `stpage pm=.. addr=.. data=..`：
   - `page_mode=0`：`[0xFF, (addr>>15)&0xFF, (addr>>7)&0xFF]`（vendor/现在）
   - `page_mode=1`：`[0xFF, (addr>>16)&0xFF, (addr>>8)&0xFF]`
   - `page_mode=2`：先单独写 `0xFF`，再写 `[(addr>>15)&0xFF, (addr>>7)&0xFF]`
   → 找出能同时命中 trim 与 0x2F000 的编码。
3. 可选写测试（`selftest_write=1`，默认 **0**）：只写 scratch `selftest_addr`（默认 0x2F000），
   用 **wmode 0/1/2/3**（wmode3 = 0xFF 单字节 + 高/中页字节 + 数据 放在同一个 spi_message，CS 全程拉低），
   每种写后跟 8 种读配置回读（打印 bad 计数与 16B payload），最后 regmap 路径复测。
4. 可选 bootloader reset（`selftest_reset=1`，默认 0）——默认不写入任何东西，**不会破坏 IC**。

**恢复办法**：若实验把 trim 读坏（读 0），断电重启即可（IC 寄存器状态，不持久化）。

### 16.4 产物与参数

`touch-out/novatek-nt36xxx-spi-v11.ko`
- sha256 `d5a5615037df4acead34b67fcf27896bf4002d016834cf498fbe226c70d6d9c4`
- vermagic `7.2.3-sm61x5 SMP preempt mod_unload aarch64`；符号 0 缺失

| 参数 | 默认 | 说明 |
|---|---|---|
| `selftest` | 1 | 下载前跑自检 |
| `selftest_only` | **0** | 默认自检后继续下载；1 = 只自检 |
| `selftest_write` | **0** | 1 = 额外做 pattern 写测试（会写 scratch 0x2F000） |
| `selftest_reset` | **0** | 1 = 自检前跑 bootloader reset |
| `selftest_addr` | 0x2F000 | scratch SRAM 地址 |
| `page_mode` | 0 | page select 编码实验（0/1/2） |
| `spi_rd_fast_disable` | 0 | 默认不写 SPI_RD_FAST（v10 起） |

### 16.5 实机测试（重启恢复后，只读第一轮）

```bash
ssh … 'sudo rmmod novatek_nt36xxx_spi 2>/dev/null; sudo insmod /tmp/novatek-nt36xxx-spi-v11.ko selftest_only=1'
sleep 6
ssh … 'sudo dmesg | grep -E "SELFTEST|stread|stpage|streg|bootloader reset" | tail -260'
```

回传这段即可。重点看：
1. `stread` 各地址 payload 是否相同（验证 H3）；
2. `stpage pm=0/1/2` 下 0x1F64E 与 0x2F000 的 data：**如果 pm=1 或 pm=2 能让 0x2F000 读出与 pm=0 不同的内容**，
   说明页编码找到了；再对比 trim 是否仍正确。
3. 若只读扫描都正常，再做第二轮写测试：
   `sudo rmmod …; sudo insmod /tmp/novatek-nt36xxx-spi-v11.ko selftest_only=1 selftest_write=1`

判定（供 v12）：
- pm=1 或 2 下 trim+0x2F000 都返回各自地址的数据 → 采用该编码，重新跑固件下载；
- 所有 pm 下 0x2F000 仍是同一固定流 → 说明 IC 的 xdata 访问方式与 vendor 源码语义不同，
  v12 需要研究 vendor 的 `spi-geni-qcom` 下游差异（`spi-cs-clk-delay=200`、`spi-inter-words-delay=0`）
  或改用 vendor 的读实现逐字节复刻（含 CS/时钟延迟）。


---

## 17. v12（2026-11-22 18:0x）— 写未生效 + DMA 安全缓冲 + 寄存器写读验证

### 17.1 v11 实机结论（lead）

`selftest_only=1 selftest_write=1 selftest_reset=1 selftest_addr=0x00000`：

- 写帧日志看起来完全正确：`page select ... bytes=ff 00 00 ret=0`；`write ... frame=80 a5 5a c3 ... ret=0`（wmode0/1/2/3 都 ret=0）；
- 写后读回：
  - `rmode=0 skew=0` → 全 `ff`（像没写进去）；
  - `rmode=1 skew=0` → **每次随机不同**（`84 e2 2c 53 ...` / `06 d6 08 4e ...`）；
  - 0x00000 / 0x27110 两个地址读回**完全相同**，mode1 甚至不同地址返回同一串。
- 结论：**写没有真正落到 SRAM**；且 **mode1 读可能是坏的**（每次随机、不同地址同串），
  而 mode0 读在 trim 地址正常、在 SRAM 地址读回全 ff（"未写入"的合理值）。

v11 的 page_mode 扫描没有解决 → 不是 page-select 编码问题（至少不是唯一问题）。

### 17.2 v12 的重点怀疑与改动

1. **DMA 安全缓冲（重点）**：v11 之前 `nt36xxx_spi_read_addr` 短读用栈上 `stack_buf[512]` 作 rx，
   geni SPI 可能会对 rx 走 DMA（尤其 mode1 全双工/较长读），栈地址非 DMA 安全 → 数据随机/损坏。
   v12 起**所有** SPI 缓冲（读 rx、写 page/frame、selftest 写缓冲）全部改为
   `kmalloc(..., GFP_KERNEL | GFP_DMA)`，读 dump 里打印 `rxbuf=%px` 便于确认。
2. **regmap 写路径重写**（原来用 `kmemdup` 后把 page 覆盖在前 4 字节、数据从 `data1+3` 发，偏移非对齐）：
   现在 page / frame 分两个 DMA-safe 缓冲，帧格式与 vendor 一致：
   page = `[0xff, (reg>>15), (reg>>7)]`，frame = `[reg&0x7f|0x80, payload...]`；
   并新增两种可选写帧：
   - `write_mode=0`（默认）：page、frame 分两次 `spi_write`（vendor 风格）；
   - `write_mode=1`：page+frame 同一 `spi_message`（CS 全程低）；
   - `write_mode=2`：page+frame 合并为一次 `spi_write`。
3. **`page_delay_us` 参数**（默认 0）：page select 写完成后、下一次传输前 `udelay()`。
   vendor 下游 geni 有 `spi-cs-clk-delay=200`，mainline 没有；若 IC 需要 page select 稳定时间，
   试 `page_delay_us=100/200/500/1000`。
4. **selftest 新增 3 组测试**：
   - **寄存器写读验证**（一锤定音）：写 `0x3F10D=0x01`（BOOT_RDY）、`0x3F118=0x23`、`0x3F0FE=0x69`，
     每次写后用 mode0/1 × skew0/1/2 各读 8 字节并打印 `regwr`/`regrd`；
   - **读一致性**：对 `0x2F000 / 0x3F118 / 0x21C00` 每个配置连续读 4 次（`consist` 行），
     区分"读随机" vs "内容真是 ff"；
   - **写组合矩阵**（`selftest_write=1` 时）：wmode0..3 + regmap `write_mode`0..2 ×
     `page_delay_us` 0/100/200/500/1000，组合写入 scratch 0x2F000，每次后跟 8 种读配置回读。

### 17.3 产物与参数

`touch-out/novatek-nt36xxx-spi-v12.ko`
- sha256 `912bf9fe8acda4f57539f97099c993a48661d18f332d86d2b7b78d79d0fa6b4f`
- vermagic `7.2.3-sm61x5 SMP preempt mod_unload aarch64`；符号 0 缺失

| 参数 | 默认 | 说明 |
|---|---|---|
| `selftest` | 1 | 下载前跑自检 |
| `selftest_only` | 0 | 1 = 只自检 |
| `selftest_write` | 0 | 1 = 跑 pattern 写矩阵（会写 scratch/寄存器，可能需断电恢复） |
| `selftest_reset` | 0 | 1 = 自检前 bootloader reset |
| `selftest_addr` | 0x2F000 | scratch SRAM 地址 |
| `write_mode` | 0 | 写帧：0 两次写 / 1 一个 message / 2 一次 transfer |
| `page_delay_us` | 0 | page select 后延时（us） |
| `page_mode` | 0 | page select 编码（0/1/2） |
| `spi_rd_fast_disable` | 0 | 默认不写 SPI_RD_FAST |
| `read_mode/read_skew` | 0/1 | 寄存器类读 |
| `trim_mode/trim_skew` | 1/2 | trim 读 |
| `event_mode/event_skew` | -1/-1 | 事件读（继承寄存器类） |

### 17.4 实机测试（手机已恢复）

第一轮（只读 + 寄存器写读验证）：
```bash
ssh … 'sudo rmmod novatek_nt36xxx_spi 2>/dev/null; sudo insmod /tmp/novatek-nt36xxx-spi-v12.ko selftest_only=1'
sleep 8
ssh … 'sudo dmesg | grep -E "SELFTEST|stread|stpage|streg|regwr|regrd|consist|rxbuf" | tail -300'
```

第二轮（写矩阵）：
```bash
ssh … 'sudo rmmod novatek_nt36xxx_spi; sudo insmod /tmp/novatek-nt36xxx-spi-v12.ko selftest_only=1 selftest_write=1'
sleep 15
ssh … 'sudo dmesg | grep -E "selftest|after-wmode|rm-wm|regwr|regrd|consist" | tail -400'
```

判定：
- `regwr` 后 `regrd` 能读回写入值 → 寄存器写路径 OK，问题只在 SRAM 写（看写矩阵/delay 组合）；
- `regrd` 仍全 ff/随机 → 写路径整体有问题（回到 SPI 帧/CS/时钟层面）；
- `consist` 同配置 4 次读结果稳定 → 读可靠；随机 → 读路径还有问题（DMA/时序）；
- 若 v12 的 DMA-safe 修好后 mode1 读取恢复正常，则 v11 的"随机流"就是栈缓冲 DMA 问题。

### 17.5 恢复办法

写测试可能把 IC 状态弄坏（trim 读 0）→ **断电重启**即可恢复（寄存器状态不持久化）。
只读诊断用 `selftest_only=1`（不传 selftest_write）时不会写 SRAM，但 **regwr 测试仍会写 3 个寄存器**
（BOOT_RDY/ILM_LEN/SWRST），如不希望写可传 `selftest=0` 直接跳过整个自检。


---

## 18. v13（2026-11-22 18:3x）— SPI 控制器层：vendor CS→CLK delay 支持（需重编内核 Image）

### 18.1 结论：`spi-geni-qcom` 在 r1 内核里是 built-in，不能做成 .ko

- r1 配置：`CONFIG_SPI_QCOM_GENI=y`（**built-in**），所以 lead 要求的 `spi-geni-qcom-v13.ko` 不可行
  （重复符号/驱动冲突，且 built-in 驱动无法用模块替换）。
- 替代方案：**修改源码树里的 `drivers/spi/spi-geni-qcom.c`，重编内核 `Image`，重新打 boot.img 刷 boot 分区**。
  模块（触摸驱动等）vermagic 不变（仍 `7.2.3-sm61x5`），rootfs 里的现有 .ko 可继续加载。

### 18.2 vendor 与主线 geni-spi 的差异（源码对照）

vendor `lime-q-oss/drivers/spi/spi-geni-qcom.c`（已抓到 `refs-spi/vendor-spi-geni-qcom.c`）：

| 项目 | vendor 下游 | 主线 7.2.3（我们树里） |
|---|---|---|
| delay 数据来源 | `spi_slv->controller_data`（`struct spi_geni_qcom_ctrl_data`） | 无 |
| CS→CLK delay | `setup_fifo_params()` 写 `SE_SPI_DELAY_COUNTERS(0x278)`：`bits19:10 = spi_cs_clk_delay` | 宏已定义但**没有任何代码写出该寄存器** |
| inter-words delay | 同寄存器 `bits9:0` = `spi_inter_words_delay` | 同左，未实现 |
| DT 属性 | 由 **vendor 触摸驱动** `fill_ctrl_data()` 读取 **SPI 子节点**的 `spi-cs-clk-delay` 并挂到 `client->controller_data`；`spi-inter-words-delay` 在驱动里注释掉（保持 0） | 无解析 |
| lime vendor DT | `spi-cs-clk-delay = <0xc8>`（200）；`spi-inter-words-delay = <0x00>` | 我们的 DTS 之前没有 |

寄存器单位：寄存器值 = `delay << 10`（CS→CLK 在 SE 时钟域计数），vendor lime 写 200。

### 18.3 本次改动（源码）

1. `drivers/spi/spi-geni-qcom.c`：
   - `struct spi_geni_master` 增加 `cs_clk_delay/inter_words_delay/delay_parsed`；
   - `setup_fifo_params()` 中（每条 message 都会调用）第一次从 **SPI 子节点** 解析
     `spi-cs-clk-delay` / `spi-inter-words-delay`，并在非 0 时写 `SE_SPI_DELAY_COUNTERS`：
     `writel(FIELD_PREP(SPI_CS_CLK_DELAY_MSK, d) | FIELD_PREP(SPI_INTER_WORDS_DELAY_MSK, iwd), base + 0x278)`；
   - 每次 message 重新写该寄存器，避免 runtime PM/SE reset 丢失。
2. `arch/arm64/boot/dts/qcom/sm6115-xiaomi-lime.dts` 触摸子节点增加：
   ```dts
   spi-cs-clk-delay = <200>;
   spi-inter-words-delay = <0>;
   ```
3. 新增 `scripts/make-bootimg-from-image.sh`：用"已编译 Image + initramfs + dtb"直接打 boot.img（不依赖 kernel apk）。
4. 重编：`build-kernel/` 用 **r1 原始 config**（未加触摸 Kconfig 选项），只应用 SPI 补丁；
   `Image` + `sm6115-xiaomi-lime.dtb` 产出后打成 `pmos-boot-v13-csdelay.img`。

### 18.4 快速验证（不用刷机，先试 devmem）——强烈建议先做这个

`SE_SPI_DELAY_COUNTERS` 物理地址 = SPI2 SE base(0x4a88000) + 0x278 = **0x4a88278**；值 = `200<<10 = 0x32000`。

手机（当前 r1 内核，root）上执行：
```bash
# 0) 工具检查（busybox 通常自带 devmem；没有可 apk add busybox）
which devmem || busybox | grep -q devmem

# 1) 读当前值（预计 0）
sudo devmem 0x4a88278 32

# 2) 写 vendor 的 CS→CLK delay = 200 → 0x32000
sudo devmem 0x4a88278 32 0x32000
sudo devmem 0x4a88278 32

# 3) 重新加载触摸驱动，观察 regwr/regrd 是否变正常
sudo rmmod novatek_nt36xxx_spi 2>/dev/null
sudo insmod /tmp/novatek-nt36xxx-spi-v12.ko selftest_only=1 selftest_write=1
sudo dmesg | grep -E "regwr|regrd|after-wmode|sram verify" | tail -80

# 4) 恢复（若无效）
sudo devmem 0x4a88278 32 0
```
- 若 `regrd` 能读回写入值 → **cs-clk-delay 就是根因**，刷 v13 内核即可长期生效；
- 若值仍随机 → 说明还需别的下游差异（如 `spi-inter-words-delay`、CS toggle 行为），继续查；
- 注意 devmem 写入可能在 runtime PM/SE reset 后丢失，测试时尽快加载触摸模块。

### 18.5 刷入 v13 内核（boot.img）

产物（见 18.6）：`touch-out/pmos-boot-v13-csdelay.img`
刷法（与之前相同，boot = `/dev/sde49`，需要先换 C 口线到手机）：
```bash
# 手机进入 fastboot 后：
fastboot flash boot pmos-boot-v13-csdelay.img
fastboot reboot
# 或 pmOS 内：scp 后 dd if=... of=/dev/sde49 bs=1M conv=fsync
```
注意事项：
- boot.img 里已含**新 dtb**（含 delay 属性）；dtbo 保持 erase 状态；
- 新内核与现有模块 vermagic 相同（`7.2.3-sm61x5`），rootfs 里的触摸模块无需重装；
- 首次启动后看 `dmesg | grep -i geni` 应出现 `SPI delay counters: cs_clk_delay=200 ...`；
- 若新内核无法启动，回刷 `pmos-boot-golden.img`（已知可启动）。

### 18.6 产物（已构建）

| 文件 | 大小 | sha256 |
|---|---|---|
| `touch-out/pmos-boot-v13-csdelay.img` | 41,107,456 B | `15b383780e2e60f3206cf7411f8bfa2bac2e5f575c3f1ee985316183ea42af09` |
| `touch-out/v13-Image` | 29,057,536 B | `ece8d67beafd693ae8a8ab45db341c23e235ead921bc55d4e5c8f28499bb0e77` |
| `touch-out/sm6115-xiaomi-lime-v13.dtb` | 63,451 B | `c6764a47e1f8fcf0e83d339dc710285b1378eb1cfa3c578b34940290f54e3580` |

构建验证：
- `build-kernel/include/generated/utsrelease.h` → `"7.2.3-sm61x5"`（无 `+`，模块可加载）；
- `strings v13-Image | grep "SPI delay counters"` → 补丁已编入；
- DTB 解包含 `spi-cs-clk-delay = <0xc8>; spi-inter-words-delay = <0x00>;`；
- 构建配置 = r1 原始 config（`diff` 仅编译器版本号差异），未改 CONFIG 行为。

### 18.7 风险与回退

- 这是第一次重编**内核 Image**（之前只编模块/DTB）：config 用 r1 原样（含 CFI/DEBUG_INFO/BTF），
  编译应产出与 r1 同版本的 Image；若启动异常，回刷 `pmos-boot-golden.img`。
- 内核改动只加"从 DT 读两个属性并写 0x278"这一段，默认属性为 0 时行为与主线完全一致（无风险）。
- devmem 方式不改内核，可随时写回 0 恢复。
