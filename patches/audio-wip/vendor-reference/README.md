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
