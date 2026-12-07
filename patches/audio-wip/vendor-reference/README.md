# Vendor (CAF) audio reference for lime / bengal

Source: `https://github.com/xiaomi-redmi-9t/lineageos_android_kernel_redmi_9t_sm6115`
branch `lime-lineage-21`, `techpack/audio/` (CAF audio-kernel for SM6115).

Selected files (the full techpack is 14 MB, kept out of the repo):

- `bengal.c` — vendor machine driver for bengal; WCD937x MBHC/headset setup,
  backend DAI tables and `.be_hw_params_fixup`.
- `bengal-port-config.h` — per-AFE-port config for bengal.
- `msm-dai-q6-v2.c` — vendor AFE/DSP DAI driver, incl. CDC-DMA port config
  (`msm_dai_q6_cdc_dma_hw_params`, `active_channels_mask`, minor version).
- `apr_audio-v2.h` — APR/AFE command definitions (`AFE_PORT_ID_RX_CODEC_DMA_RX_0 = 0xB030`,
  `afe_param_id_cdc_dma_cfg_t`, etc.).

Findings so far from the comparison:

- AFE port IDs match mainline (`0xB030` for RX codec DMA RX0, `0xB036` for
  TX codec DMA TX3, ...).
- The CDC-DMA parameter struct matches mainline field-for-field (incl.
  `cdc_dma_cfg_minor_version = AFE_API_VERSION_CODEC_DMA_CONFIG`,
  `active_channels_mask`, `data_format`).
- Vendor PCM/ASM start: `q6asm_run(ac, 0, 0, 0)` in the PCM driver trigger,
  ADM routing programmed by `msm-pcm-routing-v2.c` using LPASS_BE_* backend
  ids.  The routing is set up through `msm_pcm_routing_reg_phy_stream()`
  when the FE PCM is opened — in mainline the equivalent
  `q6routing_stream_open()` runs from the FE prepare after the BE AFE port
  has already been started; the DSP order/sequence may matter on bengal
  firmware.
- Still open: the mainline q6asm/q6adm/q6afe sequence in which the ADM
  matrix is mapped relative to the AFE device start and ASM RUN.

## Deeper comparison (results)

Checked against `techpack/audio/asoc/{bengal.c, msm-pcm-routing-v2.c,
msm-dai-q6-v2.c}`:

| item | vendor (CAF, lime) | mainline | verdict |
|---|---|---|---|
| AFE port id for WCD playback | `msm-dai-cdc-dma-dev.45104` = 0xB030 | `AFE_PORT_ID_RX_CODEC_DMA_RX_0` = 0xB030 | same |
| AFE codec-DMA config | `afe_param_id_cdc_dma_cfg_t` with minor version 0x1, sample rate, bit width, num channels, active channels mask | identical struct and defaults | same |
| ADM COPP port id | `get_port_id()` is the identity for codec-DMA ports -> 0xB030 | `q6afe_get_port_id()` -> 0xB030 | same |
| ADM topology | `msm_routing_get_adm_topology()` falls back to `NULL_COPP_TOPOLOGY` without ACDB calibration | `NULL_COPP_TOPOLOGY` always | same (no ACDB on either) |
| Routing timing | ADM route registered in PCM prepare after `q6asm_open_write`, before format block | same order in `q6asm_dai_prepare` | same |
| Backend DAI link | codec = `bolero_codec` / `rx_macro_rx1`, platform = `msm-pcm-routing` | codec = `<&wcd9375 0>, <&swr1 0>, <&rxmacro 0>`, platform = q6routing | equivalent split in mainline |
| ASM run | `q6asm_run_nowait(ac, 0, 0, 0)` in trigger | `q6asm_run_nowait(stream_id, 0,0,0)` | same |

So the vendor and mainline command sequences look identical; no parameter
mismatch was found in this pass.  The remaining suspicion is either
(a) something in the ADSP firmware/state on this particular MIUI firmware
build, or (b) the exact ADM/ASM sequencing when the FE PCM is opened by
ALSA (DSO ordering), which would need runtime tracing rather than source
diffing.

Note: the v3 upstream audio series only ever exercises the **WSA path**
(`RX_CODEC_DMA_RX_1`, `<&swr1 3>, <&rxmacro 1>`) and **VA capture**
(`VA_CODEC_DMA_TX_0`) - the plain WCD937x headphone playback link
(`RX_CODEC_DMA_RX_0`) that we added from the sm8250 template may never have
been tested on bengal in mainline.
