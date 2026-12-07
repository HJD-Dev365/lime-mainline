# geni-spi vendor timing patch (needed for touch on mainline)

The 7.2.3 pmOS kernel carries a small patch to `drivers/spi/spi-geni-qcom.c`
that is **not in mainline** and is required for the Novatek NT36672A touch
controller on lime to work:

- new per-transfer fields `cs_clk_delay` / `inter_words_delay`
- read `spi-cs-clk-delay` and `spi-inter-words-delay` from the SPI device
  node (vendor DT: cs-clk-delay=200, inter-words=0)
- write them into the GENI `GENI_SER_M_CLK_CFG`(?) delay register:
  bits 19:10 = CS-to-CLK delay, bits 9:0 = inter-words delay

Without this patch, SPI reads from the touch chip return garbage on mainline
7.4 (`novatek-nt36xxx-spi: Firmware reset failed`, INIT never reached),
even though the same module works on the 7.2.3 kernel.

`spi-geni-qcom-7.2.3-ported.c` is the full patched 7.2.3 source for
reference; the same change has to be forward-ported to the 7.4 driver
(then rebuild `spi-geni-qcom` module into `/lib/modules/7.4.0-rc6-sm61x5`).
