# Audio work-in-progress (WCD9375 / SoundWire / QDSP6) — 2026-12-07

## Current status: SOUND CARD WORKS, DSP playback stalls

What is confirmed working on the device (Xiaomi lime, shipped kernel kept,
audio drivers built as modules against the running kernel's `/proc/config.gz`):

```
$ cat /proc/asound/cards
 0 [X9Tlime]: sm4250 - Xiaomi Redmi 9T (lime)
$ aplay -l
card 0: MultiMedia1/2/3 playback devices
$ cat /sys/bus/soundwire/devices/*
sdw:2:0:0217:010a:00:4   (WCD9375 RX, bound)
sdw:3:0:0217:010a:00:3   (WCD9375 TX, bound)
```

- Upstream SM6115 LPASS + WCD937x DTS from the Linaro "qrb4210-rb2 audio"
  series v3 is used (see `sm6115-lime-audio.dtsi` and the LINKS in the commit
  message). q6afe/q6adm/q6asm/q6routing, both SoundWire masters, rx/tx/va
  macros, WCD9375 codec and the `qcom,qrb4210-rb2-sndcard` machine driver all
  probe with no errors.
- Headset jack is registered, DAPM routing for HPHL/HPHR works.
- Playback routing control
  `RX_CODEC_DMA_RX_0 Audio Mixer MultiMedia1` enables the DPCM path
  (MultiMedia1 -> WCD Playback, FE/BE hw_params/prepare all succeed).

## Remaining blocker

`aplay -D hw:0,0` opens, the DSP accepts ASM open/format/run, but the ASM
stream never consumes buffers: no ASM_DATA_EVENT_WRITE_DONE arrives during
playback, so ALSA reports `write error: I/O error` after the write timeout.
Kprobes show q6asm_run_nowait()=0, q6afe_port_start()=0,
q6adm_open()/q6adm_matrix_map() succeed; `snd_pcm_period_elapsed` fires only
when the stream is torn down. Writes sent before RUN were rejected by this
DSP firmware with `ADSP_ENOTREADY (0x0a)` (logged with the local q6asm patch);
after reordering (RUN then queue) writes are accepted but still not consumed,
so the ASM->ADM->AFE path looks like the missing link.

## Kernel-module workarounds in `kernel-changes/`

- `Makefile`, `wcd937x.c`, `wcd937x-sdw.c`: WCD937x core + SDW glue merged
  into one module (`snd-soc-wcd937x.ko`) because the two stock modules
  reference each other's symbols (cyclic module dependency on this kernel).
- `q6asm.c`: temporary dev_err instrumentation on RUN/data command status
  (needed to discover the ~0x0a ENOTREADY responses) + data-cmd error logs.
- `q6asm-dai.c`: queue buffers *after* RUN (DSP on this firmware rejects
  pre-RUN data commands) — this removed the ENOTREADY errors; still no
  consumption, so keep it as a diagnostic patch.

## Also needed (device-side, not in repo)

- `snd-soc-core.ko` rebuilt with `CONFIG_SND_SOC_COMPRESS=y` and
  `snd-compress.ko` (`CONFIG_SND_COMPRESS_OFFLOAD=m`) because q6asm-dai uses
  the compress API and the shipped core had it disabled.
- `regmap-sdw.ko` built as a module (shipped kernel has REGMAP_SOUNDWIRE
  unset), `snd-soc-wcd-common.ko`, and the audio module set from
  `build-run/`.
- Old `.ko.zst` copies must be moved away when replacing modules (the
  on-device depmod prefers them over the newly installed `.ko` files).

## Next ideas

1. Check whether the AFE port needs more setup (q6afe port params / SWR
   runtime) before data will flow; compare against a known-good WCD938x
   machine on sm8250.
2. Try building the kernel from this tree with the **running config**
   (earlier non-booting kernel used a different config) and then enable
   everything built-in — removes all module-version mismatches.
3. Failing that, dump ADSP/APR traffic or use the vendor's ADSP firmware
   debugging interface.

## Upstream references

- `[PATCH v3 07/12] arm64: dts: qcom: sm6115: add LPASS devices`
  <https://lore.kernel.org/linux-devicetree/20250522-rb2_audio_v3-v3-7-9eeb08cab9dc@linaro.org/>
- `[PATCH v3 08/12] arm64: dts: qcom: sm4250: add soundwire and dmic pins`
- `[PATCH v3 09/12] arm64: dts: qcom: qrb4210-rb2: add wcd937x codec support`
- `[PATCH v3 11/12] ... WSA audio playback`, `[PATCH v3 12/12] ... VA capture`

## 2026-12-07 late-session deep-dive: DSP accepts everything but never pulls

With full ASM callback logging (temporary dev_err in q6asm.c) the whole
command sequence is visible and clean:

```
ASM cb op=0x110e8 rsp=0x10db3 token=0x1 status=0x0   # OPEN_WRITE_V3  OK
ASM cb op=0x110e8 rsp=0x10daa token=0x1 status=0x0   # FORMAT block  OK
ASM cb op=0x110e8 rsp=0x10d98 token=0x1 status=0x0   # RUN_V2        OK
ASM cb op=0x10d99 rsp=0xfff80000 token=0x61800000 status=0x1  # WRITE_DONE
```

Decoding: APR token = dsp_buf | (len << 16) (`len`=0x6180 = period bytes),
and the WRITE_DONE payload carries the buffer IOVA (lsw=0xfff80000,
msw=0x1 => 0x1_fff80000, stepping by 0x6180 per buffer). This matches the
driver's expected address exactly, so buffer mapping/accounting is fine.

But the four WRITE_DONE events only arrive in one burst at stream
teardown/EOS, never during playback: the DSP never consumes the ASM
buffers while the stream runs. Since AFE port start (0xB030), ADM device
open, ADM matrix map, SWR stream prepare/enable all return success, the
remaining suspect is the AFE codec-DMA port / ADM COPP data path on this
particular ADSP firmware (SM6115 bengal firmware vs the SM8250 numbering
in q6afe.h, or a missing port parameter). Playback timing out -> ALSA
"write error: I/O error". Microphone capture is blocked by the same issue.

## 2026-12-07 17:42 - BREAKTHROUGH: lime speaker is a WSA8815 in I2C analog mode

The vendor lime DTB has an **enabled** `wsa881x-i2c-codec@44` node (I2C
address 0x44, "qcom,wsa881x-i2c-codec") next to PM8008 etc. Together with
the vendor audio-routing entry `"SpkrMono WSA_IN", "AUX"` and
`qcom,wsa-max-devs = <0>`, this means the speaker on lime is driven by a
**WSA8815 in I2C (analog) mode**, exactly the setup the upstream v3 series
was written for (qrb4210-rb2 has the same WSA8815 analog amp!). That is why
the series includes `ASoC: codecs: add wsa881x-i2c amplifier codec driver`
(patch 06) and the WSA DAI link on `RX_CODEC_DMA_RX_1` / `<&swr1 3>` /
`<&rxmacro 1>` (patch 11).

Meanwhile the plain WCD937x headphone link (`RX_CODEC_DMA_RX_0`) that we
wired from the sm8250 template appears to be **untested on bengal in
mainline**, and that is the link that stalls.

The complete upstream patch 06 diff is saved next to this file as
`upstream-v3-06-wsa881x-i2c.patch` (adds `wsa881x-common.h`,
`wsa881x-i2c.c`, Kconfig/Makefile changes and refactors `wsa881x.c`).

### Next plan

1. Apply/adapt patch 06 to this 7.2.3 tree, enable `SND_SOC_WSA881X_I2C`
   and `SND_SOC_WSA881X_COMMON` as modules against the running kernel
   config; then load `snd-soc-wsa881x-i2c` and confirm the amp probes at
   0x44 (i2c bus: the vendor node lives under the PM8008/i2c controller -
   identify the controller from the vendor DTB, likely `i2c@4a84000`).
2. Add the WSA DAI link exactly like upstream patch 11:
   cpu `<&q6afedai RX_CODEC_DMA_RX_1>`, codec `<&wsa881x>, <&wcd9375 0>,
   <&swr1 3>, <&rxmacro 1>`, platform q6routing; plus the
   `"IN3_AUX","AUX_OUT"` and `"SpkrMono WSA_IN","AUX"` routing.
3. Test `aplay` -> speaker. If this path works, the same framework then
   unlocks VA/DMIC capture (patch 12) for the microphone.

## WSA8815 bus/power findings (next-session notes)

Vendor DTB puts both WSA881x I2C nodes on **QUP SE1: `i2c@4a84000`**
(mainline `i2c1` label in sm6115.dtsi), next to PM8008@9 and SMB1355@c:

```
qupv3_se1_i2c: i2c@4a84000
  pm8008_9: qcom,pm8008@9            (reg 0x09)
  wsa881x-i2c-codec@e  status=disable (reg 0x0e, digital block)
  wsa881x-i2c-codec@44                (reg 0x44, analog block, enabled)
  qcom,smb1355@c
```

Vendor uses 8-bit I2C addresses.  Mainline i2c_client addresses are 7-bit,
so 0x0e -> 0x07 and 0x44 -> 0x22, and the upstream `wsa881x-i2c` driver
creates its analog client at `client->addr + I2C_ANALOG_OFFSET` (0x36 in
*digital* address space), i.e. with a node at 7-bit 0x07 the analog part
would be 0x3d - so the upstream offset arithmetic assumes an 8-bit-style
address convention.  When adding the DT node, verify by scanning the bus
(boot a DTB with i2c1 enabled, then `i2cget`/i2c-tools or a tiny helper)
whether the amp answers at 0x07/0x22, 0x0f/0x22 or another pair; adjust the
driver offset/constant accordingly.

PM8008 L7 (1.8 V) is the WSA analog supply on lime; the disabled vendor
digital node had `qcom,wsa-analog-clk-gpio` + `qcom,wsa-analog-reset-gpio`
(phandles 0x3bd/0x411) - those pins need to be identified from the vendor
DTB (TLMM/lpass_tlmm) and modeled as `mclk-gpios`/`powerdown-gpios` for
the mainline driver.

## 2026-12-08 音频诊断进展（会话延续）

### 复现与定位

加载完整模块栈（脚本 `/usr/local/bin/load-audio.sh`）后声卡正常注册，路由
`RX_CODEC_DMA_RX_0 Audio Mixer MultiMedia1` 可打开，但 `aplay` 仍报
`write error: I/O error`。加日志（q6afe/q6afe-dai/q6asm-dai）后确认：

```
q6dma_hw_params: dai_id=0x71 rate=48000 ch=2 bw=16
q6afe_port_start: port_id=0xb030 cfg_type=0x102b8     <- AFE 端口启动成功
AFE port 0x71 started
ASM cb OPEN_WRITE_V3 / RUN 均 status=0
q6asm_dai_trigger cmd=1(START) ret=0 queued=24960 started=1
[0.58s 后] q6asm_dai_trigger cmd=0(STOP) ... (aplay 已报错退出)
ASM cb 0x10d99(WRITE_DONE) x4 status=0x1   <- 只在 STOP 之后一次性返回
```

结论：**DSP 收下 4 个 buffer 后不推进**，直到停止/EOS 才把 buffer 全部退回
（status=1），所以 `pcm_write` 等不到周期回调而报 EIO。也就是说我们按
sm8250 模板加的那条 WCD937x 耳机链路（`RX_CODEC_DMA_RX_0`）在 bengal 上
并没有真正把数据送到 codec。

### 正确路径：上游 v3 系列（WSA8815 I2C 模拟模式）

已从 lore 抓取完整 12 补丁系列
（"qrb4210-rb2: add wsa audio playback and capture support", v3, 2025-05-22）：
`upstream-v3-12/`（00 封面 + 01..12 补丁）。

关键信息（patch 10/11）：

```dts
&i2c1 {
    wsa881x: amplifier@f {
        compatible = "qcom,wsa8815";
        reg = <0x0f>;                    /* digital I2C address */
        clocks = <&q6afecc LPASS_CLK_ID_MCLK_2 LPASS_CLK_ATTRIBUTE_COUPLE_NO>;
        powerdown-gpios = <&lpass_tlmm 16 GPIO_ACTIVE_LOW>;
        mclk-gpios = <&lpass_tlmm 18 GPIO_ACTIVE_HIGH>;
        sound-name-prefix = "SpkrMono";
        #sound-dai-cells = <0>;
    };
};
/* sound card */
audio-routing = "IN3_AUX", "AUX_OUT", "SpkrMono WSA_IN", "AUX";
wsa-dai-link {
    link-name = "WSA Playback";
    codec { sound-dai = <&wsa881x>, <&wcd937x 0>, <&swr1 3>, <&rxmacro 1>; };
    cpu { sound-dai = <&q6afedai RX_CODEC_DMA_RX_1>; };
    platform { sound-dai = <&q6routing>; };
};
```

### lime 与 rb2 的差异（重要）

原厂 lime DTB（`/tmp/fdt.dts`）：

- WSA digital node `wsa881x-i2c-codec@e`（disabled），analog node
  `wsa881x-i2c-codec@44`（enabled）：**digital 8-bit 0x0e / analog 8-bit 0x44**
  → 7-bit: **0x07 / 0x22**，偏移 0x1b（7-bit）。
- 上游驱动固定 `I2C_ANALOG_OFFSET=0x36`（rb2 的 7-bit 0x0f→0x45 配对），
  与 lime 的 0x1b 偏移**不一致** → backport 时要让 analog 地址可配
  （例如 DT 属性 `qcom,analog-i2c-addr = <0x22>`）。
- lime 的 MCLK/analog-clk gpio = **LPI GPIO18**（与上游一致），
  analog-reset/powerdown = **LPI GPIO106**（vendor msm_cdc_pinctrl@106）。

### 已完成

- v3 patch 05/06 已套到 7.2.3 源码并修正 7.x API 差异：
  - `snd_soc_kcontrol_component()` → `snd_soc_dapm_kcontrol_to_component()`
  - `wsa881x_priv.driver` 改为可写指针（`devm_kmemdup` 副本）
- **`snd-soc-wsa881x-common.ko` 与 `snd-soc-wsa881x-i2c.ko` 编译成功**
  （源码备份在 `backport-7.2.3/`）。

### 下一步（待续）

1. 给 wsa881x-i2c 增加可选 DT 属性指定 analog I2C 地址，lime 用 0x22。
2. lime DTS 增加 `&i2c1` WSA 节点（reg 0x07，mclk LPI18，powerdown LPI106）
   与 `WSA Playback` DAI link（RX_CODEC_DMA_RX_1 + wcd937x/rxmacro）。
3. 重编 DTB + 模块，加载后 `aplay` 测试扬声器；麦克风走 patch 12 的 VA 采集。

## 2026-12-08 第二轮诊断（DSP 全链路确认）

把所有环节日志打开后，逐项验证播放时主机侧全部成功：

```
routing mixer RX_CODEC_DMA_RX_0 Audio Mixer MultiMedia1: be_id=113 port_id=113 val=1
q6asm_dai_prepare: session_id=1 link_id=0 stream=0
q6dma_hw_params: dai_id=0x71 rate=48000 ch=2 bw=16
q6afe_port_start: port_id=0xb030 cfg_type=0x102b8  -> AFE port 0x71 started
q6adm_open: port_id=113 path=1 topo=0x10312 ret=249(成功)
q6adm_matrix_map: path=1 num_copps=1 port0=113 copp0=0 session=1  (无错误输出)
rx_macro_hw_params: dai_id=0 rate=48000 ch=2 bw=16
wcd937x_codec_hw_params: rate=48000 ch=2 stream=0
ASM OPEN_WRITE_V3 / RUN 均 status=0
```

但 DSP 仍然**不消费数据**：播放期间无 WRITE_DONE，只有 STOP 后一次性返回
全部 buffer（status=1）。用大 buffer（1s）重试结果相同，排除启动延迟。

结论：主机侧 ASoC/Q6 命令链已全部走通（AFE 端口启动、ADM 路由、codec/macro
DAI 配置均成功 ACK），问题在 **DSP 侧该 AFE 端口没有真正流动数据**。
下一步方向：
1. 对比 vendor 内核 AFE_PORT_CMD_DEVICE_START 的实际下发字节（vendor 可能用
   不同的 start payload/顺序，例如先 COPP 后 AFE start）；
2. 检查 bengal ADSP 固件对 CDC DMA 端口是否需要额外参数
   （如 codec_dma_type / port mode / AFE_API_VERSION 变体）；
3. WSA 扬声器路径（v3 系列）仍是最接近可用的目标：芯片 I2C 无应答的供电
   问题需先解决（已确认 SD_N=TLMM106 高电平使能、MCLK=LPI18 复用正确）。

### 复现用的调试模块（设备上已安装，带 dev_info 输出）

- q6afe.ko / q6afe-dai.ko / q6asm-dai.ko / q6adm.ko / q6routing.ko：
  打印 AFE 端口启动、ADM 打开/矩阵映射、ASM 会话与触发
- lpass-rx-macro.ko / wcd937x.ko：打印 DAI hw_params 与 mute 回调
- 加载脚本 `/usr/local/bin/load-audio.sh`

## 2026-12-08 第三轮（SWR/时序全验证）

验证 SoundWire 流确实已启用，且时序正确：

```
qcom_snd_sdw_startup: cpu_dai_id=113
wcd937x_codec_hw_params: 48000 2ch
rx_macro_hw_params: 48000 2ch
sdw_prepare_stream ret=0
sdw_enable_stream ret=0        <- SWR 已真正跑起来
q6afe_port_start: port_id=0xb030 -> AFE port 0x71 started
rx_macro_digital_mute: mute=0 (unmute)
ASM OPEN_WRITE_V3 / RUN status=0
[0.6s] STOP -> 4x WRITE_DONE status=1（全部 buffer 退回，播放期间无完成）
```

录音方向（TX_CODEC_DMA_TX_3，port 0xB037）同样 stall（read error EIO，
播放期间无 READ_DONE）。因此不是 RX/耳机特有，而是 **DSP 侧 AFE 收发都不动**。

主机侧所有环节（SWR enable、macro、codec、AFE start、ADM open/matrix、
ASM run、session id 一致性）均已验证成功；剩余差异只可能在 DSP 固件对
AFE CDC-DMA 端口的处理/命令细节上。

### 后续实验清单（按成本排序）

1. 换 ASM stream mode：`q6asm-dai` open 目前用 LOW_LATENCY_PCM_MODE，
   试 DEEP_BUFFER_PCM_MODE / 其它 perf mode；
2. 换 ADM perf_mode（q6routing_stream_open 的 LOW_LATENCY_PCM_MODE）；
3. 对比 vendor 内核 `techpack/audio`（MiCode 仓库已剔除 audio 目录，
   需要另找 vendor 内核源码/Android boot 镜像反汇编）；
4. 用已知可工作的 sm8250 上游设备做同样测试，确认 mainline Q6 路径
   本身是否在这些固件上验证过。

## 2026-12-08 第四轮（ASM stream mode 试验）

试过把 q6asm-dai 的 ASM/ADM stream mode 从 LOW_LATENCY_PCM_MODE(1) 改为
LEGACY_PCM_MODE(0)：行为完全相同（播放期间无 WRITE_DONE，STOP 后 4 个
buffer 以 status=1 退回，aplay EIO）。已恢复为上游默认 LOW_LATENCY。

补充事实：vendor 内核音频源码（techpack/audio）不在 MiCode 开源仓库里
（仓库中 techpack 只有 camera/display/video/stub），所以无法直接 diff
vendor 的 AFE 启动序列；下一步要么找第三方 vendor 内核镜像反汇编，
要么在上游找到一台已知音频可用的 sm8250/sm6115 设备做对照实验。
