# Lime 特供版（超频/性能控制）— 单开分支

> ⚠️ **严重警告：本分支的 GPU 超频功能超出芯片原厂规格，可能造成设备过热、
> 电池鼓包、系统崩溃、数据丢失、硬件永久损坏，并使保修失效。使用风险完全
> 自负。如果不能接受，请留在 `main` 分支。**

本分支基于主线移植成果（pmOS 7.2.3 内核 + lime DTB），额外提供：

1. **GPU 超频（实验性，本机不稳定）**：Adreno 610 原厂最高 950 MHz
   （本机 speed bin 2）。DTS 中已加入 980 / 1050 MHz OPP
   （`kernel/gpu-oc.patch`），但**本机实测 980/1050 会导致 Adreno
   初始化超时（`adreno_idle timeout` / `gpu hw init failed: -22`），
   Phosh 无法启动**。因此默认 DTB 不启用 OC，App 也不默认提供这两档；
   补丁与实验记录保留在本分支，供换机或后续研究使用。
2. **CPU 性能调优**：CPU **不能真正超频** —— SM6115 的 CPU 频率来自
   EPSS 硬件 LUT，LUT 寄存器经实测为**只读**（见下文诊断记录），所以只
   提供调度策略/频率上下限调整（省电/均衡/性能档）。
3. **系统应用**：“Lime 特供版” GTK4/Adw 应用，可从桌面应用列表打开，
   带风险警告与一键恢复默认。

## 为什么 CPU 不能超频（实测证据）

`/sys/kernel/lime_oc` 诊断模块（`kernel/diagnostics/lime-oc.c`）实测：

| 寄存器 | 写后读回 | 结论 |
|---|---|---|
| perf_state (0x920) | 写入 0x1 → 读回 0x1 | 可写 |
| LUT freq 行 (0x110+i*32) | 写入 0xdeadbeef → 读回原值 | **只读** |
| LUT volt 行 (0x114+i*32) | 写入 → 读回原值 | **只读** |

CPU 频率 = 19.2 MHz × LUT[lval]（LUT 见
`kernel/diagnostics/lut-dump.txt`），LUT 由引导固件填充且 AP 不可写，
因此无法通过改 LUT 增加 CPU 频率。GPU 的 OPP 表在 DTS 中，可以真正超频。

## GPU 超频改动

`kernel/gpu-oc.patch`（相对主线内核 `sm6115.dtsi`）：

```dts
opp-980000000 {
    opp-hz = /bits/ 64 <980000000>;
    required-opps = <&rpmpd_opp_turbo_plus>;
    opp-supported-hw = <0x7>;   /* was 0x3：让 speed bin 2 也能用 980 MHz */
};

opp-1050000000 {
    opp-hz = /bits/ 64 <1050000000>;
    required-opps = <&rpmpd_opp_turbo_plus>;
    opp-supported-hw = <0x7>;
};
```

构建 DTB 并刷入后，`/sys/class/devfreq/5900000.gpu/available_frequencies`
增加 `980000000 1050000000`（已实测）。

### 实测结论（本机，2026-12-08）

| 配置 | 结果 |
|---|---|
| 默认最高 980 MHz | GPU 初始化超时，Phosh 起不来 |
| 默认最高 1050 MHz | 同上（`adreno_idle timeout`） |
| 启动时用 udev 规则钳制到 950（`etc/50-lime-gpu-clamp.rules`） | 钳制执行了，但 Adreno 仍初始化失败 |
| 恢复 950（stock DTB） | GPU 正常、Phosh 正常 |

> 结论：本机（speed bin 2）的 Adreno 610 无法稳定跑 980/1050 MHz，
> GPU 超频在本机不可用。若换到 bin 0/1 机器可再试本补丁。

## 安装（设备上，root）

```sh
sh install.sh
```

安装内容：
- `/usr/local/sbin/lime-oc-ctl`（唯一允许 sudo 免密执行的 helper）
- `/usr/local/bin/lime-oc`（GTK4/Adw 应用）
- 桌面项 + 图标（应用列表里的“Lime 特供版”）
- `/etc/sudoers.d/lime-oc`（只放行上述 helper）
- 卸载：删除以上文件和 `/etc/sudoers.d/lime-oc`

## 使用

打开“Lime 特供版”：
- CPU 档位：省电 / 均衡 / 性能（固定最高频）
- GPU 最高频率：原厂 950 MHz / 性能模式（锁定 950）
- “应用”写入 sysfs；“恢复默认”回到原厂设置

命令行也可用：

```sh
sudo lime-oc-ctl status
sudo lime-oc-ctl gpu simple_ondemand 1050000000
sudo lime-oc-ctl cpu performance 1804800 2016000
sudo lime-oc-ctl restore
```

## 已知限制与风险

- GPU 1050 MHz 是否能在长时间高负载下稳定取决于芯片体质，可能花屏/死机。
- 本机 EPSS CPU LUT 只读，CPU 频率上限仍为 1.8048/2.016 GHz。
- 超频不改变电压档位（GPU 使用 rpmpd turbo_plus 最高档），硅片电压余量有限。
- 温度无法从该工具读取/限制；长时间高负载请自行留意机身温度。

## 文件

```
app/        应用、helper、桌面项、图标、sudoers
kernel/gpu-oc.patch       GPU OPP 超频补丁
kernel/diagnostics/       EPSS LUT 诊断模块与 dump（只读研究用）
install.sh   设备安装脚本
```
