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
