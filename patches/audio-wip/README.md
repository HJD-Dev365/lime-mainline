# Audio work-in-progress (WCD9375 / SoundWire / QDSP6)

State: **DTS/modules prepared from the upstream patches, waiting for on-device
verification** (the test device was unavailable at the time of writing).

## Upstream references (this is the key discovery)

The exact pieces needed for SM6115 audio were posted upstream by Alexey Klimov
(Linaro) in 2024-2025:

- `[PATCH v3 07/12] arm64: dts: qcom: sm6115: add LPASS devices`
  <https://lore.kernel.org/linux-devicetree/20250522-rb2_audio_v3-v3-7-9eeb08cab9dc@linaro.org/>
  — LPASS rxmacro/txmacro/vamacro, SoundWire masters (v1.6.0),
    `lpassaudiocc`/`lpasscc` reset controllers, clock assignments.
- `[PATCH v3 08/12] arm64: dts: qcom: sm4250: add description of soundwire and dmic pins`
  — LPI pin states: tx swr on gpio0/1/2, rx swr on gpio3/4/5.
- `[PATCH v3 09/12] arm64: dts: qcom: qrb4210-rb2: add wcd937x codec support`
  — WCD937x codec node + `sdw20217010a00` RX slave on swr1 (0,4),
    TX slave on swr0 (0,3).
- `[PATCH v3 10/12] ... enable wsa881x amplifier`, `[PATCH v3 11/12] ... add WSA audio playback support`
  — WSA amplifier + `qcom,qrb4210-rb2-sndcard` machine card wiring.

The machine driver (`sound/soc/qcom/sm8250.c`) in this kernel already matches
`qcom,qrb4210-rb2-sndcard` (SoC data `sm4250`) and the DTS parser takes the
DAI links from DT, so no machine-driver change is needed.

## What was done here

- `sm6115-lime-audio.dtsi` — the audio nodes added to
  `sm6115-xiaomi-lime.dts`, following the upstream patches plus lime-specific
  board data from the vendor DTB:
  - codec reset GPIO 92, supplies LDOA9 (rxtx/px/buck) and LDOA14 (mic bias),
  - WCD playback DAI link (`RX_CODEC_DMA_RX_0`),
    WCD capture DAI link (`TX_CODEC_DMA_TX_3`), MM1-3 frontends,
    `qcom,qrb4210-rb2-sndcard` machine compatible.
- Audio modules were **built against the device's running kernel config**
  (`/proc/config.gz`): `soundwire-qcom`, `snd-soc-lpass-*`, `snd-soc-wcd937x*`,
  `snd-soc-wcd-mbhc/classh`, `snd-soc-qcom-*`, `snd-soc-sm8250`, `q6*`, `apr`.
  (All vermagic `7.2.3-sm61x5`.)
- Boot image with the audio DTB (old/shipped kernel, which boots):
  `pmos-boot-testA2-upstream-audio.img`.

Important: rebuilding the kernel Image from this tree (even with unchanged
config) produces a **non-booting kernel**, so the plan is to keep the shipped
kernel and only add modules + DTB.

## Test plan on device

```sh
# 1. blacklist the modules so boot is safe
cp blacklist-audio.conf /etc/modprobe.d/
# 2. install modules
tar -xzf lime-audio-modules-v2.tar.gz -C /lib/modules/$(uname -r)/kernel/
depmod -a
# 3. load in dependency order and watch dmesg
modprobe apr
modprobe q6core; modprobe q6afe; modprobe q6afe-dai; modprobe q6afe-clocks
modprobe q6adm; modprobe q6routing; modprobe q6asm; modprobe q6asm-dai
modprobe soundwire-bus; modprobe soundwire-qcom
modprobe snd-soc-lpass-macro-common snd-soc-lpass-rx-macro \
         snd-soc-lpass-tx-macro snd-soc-lpass-va-macro
modprobe snd-soc-wcd-mbhc snd-soc-wcd-classh snd-soc-wcd937x_sdw
modprobe snd-soc-qcom-common snd-soc-qcom-sdw snd-soc-qcom-offload-utils
modprobe snd-soc-sm8250
# 4. verify
dmesg | tail -50
cat /proc/asound/cards
aplay -l
```

Expected: SoundWire masters probe (`RX`, `VA_TX`), WCD9375 codec registers,
card `Xiaomi Redmi 9T (lime)` appears; playback routing can be set with
`amixer`/UCM.
