# Audio work-in-progress (WCD9375 / SoundWire / QDSP6)

Snapshot of the audio bring-up attempt (2026-12-07). **Not yet working.**

## What is here

- `sm6115-lime-audio.dtsi` — audio device tree added to
  `sm6115-xiaomi-lime.dts`: LPASS macro nodes (`qcom,sm6115-lpass-rx/tx/va-macro`),
  two SoundWire masters (`swr0` RX @0xa610000, `swr1` TX/VA @0xa740000),
  WCD9375 codec (`qcom,wcd9375-codec`, reset GPIO 92, supplies LDOA9/LDOA14),
  SoundWire slave devices (`sdw20217010a00`), LPI pin states, and the
  machine sound card (`qcom,sm8250-sndcard`) with Q6DSP/APR DAI links.
- Build scripts: `tools/build-batt-module.sh` pattern was reused; the audio
  modules are built against the device's running kernel config
  (`/proc/config.gz`) with these extra options enabled as modules:

```
CONFIG_SND_SOC_QDSP6=m
CONFIG_SND_SOC_SM8250=m
CONFIG_SND_SOC_WCD937X_SDW=m
CONFIG_SND_SOC_LPASS_RX_MACRO=m
CONFIG_SND_SOC_LPASS_TX_MACRO=m
CONFIG_SND_SOC_LPASS_VA_MACRO=m
```

## Status / findings

- The DTB with audio nodes boots fine with the **existing (old) kernel**
  (all audio drivers module-blacklisted).
- A kernel rebuilt from the same tree with audio options enabled does **not
  boot** (hangs, no USB). Root cause not yet found — likely a config mismatch
  against the pmaports-built kernel. Keep the shipped kernel and only add
  modules built against its `/proc/config.gz`.
- Audio modules compiled against the running kernel config:
  `soundwire-bus`, `soundwire-qcom`, `snd-soc-lpass-*`, `snd-soc-wcd937x`,
  `snd-soc-wcd937x-sdw`, `snd-soc-qcom-*`, `snd-soc-sm8250`, `q6*`, `apr`.
- Next step: load modules in dependency order on the device
  (apr -> q6core/q6afe/... -> soundwire -> macros -> wcd937x -> machine) and
  inspect `dmesg`, `/sys/bus/soundwire/devices`, `/proc/asound/cards`.

## Device note

The test device's display panel/physical screen is suspected to have hardware
damage (framebuffer/GPU pipeline still renders correctly — screenshots are
fine — but the panel output is bad).
