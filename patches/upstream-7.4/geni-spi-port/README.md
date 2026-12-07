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

## Forward-ported to 7.4 (2026-12-07 19:17)

`spi-geni-qcom-7.4-patched.c` is the patched mainline 7.4 file:

- new fields `cs_clk_delay` / `inter_words_delay` / `delay_parsed`
- `setup_spi_params()` now parses `spi-cs-clk-delay` and
  `spi-inter-words-delay` from the SPI device node and writes
  `SE_SPI_DELAY_COUNTERS` (0x278): bits 19:10 CS-to-CLK delay,
  bits 9:0 inter-words delay
- adds `#include <linux/of.h>`

The rebuilt Image (29,905,408 bytes) was flashed but the device did not
come up on that boot (needs recovery via fastboot).  This may be an
unrelated transient boot failure - the previous, unpatched 7.4 Image
booted fine.  Next session: re-test this Image; if it still fails, bisect
by reverting only the geni-spi change to confirm.

## Clean rebuild (2026-12-07 19:36)

The incremental `make Image` after the geni-spi patch produced an Image with
sha256 `61291443...` while a **clean rebuild** (fresh O= out-image) with the
same config/patch produced `d0a5ceb7...` (same size, 29,905,408 bytes).
The incremental artifact was suspected to be inconsistent - it was the one
that failed to boot.  A boot image built from the clean rebuild is saved as
`pmos-boot-mainline-7.4-touch2.img` on the host.

TODO when the device is recovered (fastboot):
1. flash `pmos-boot-mainline-7.4-irfs.img` (known-good mainline) -> sanity.
2. flash `pmos-boot-mainline-7.4-touch2.img` -> verify boot + `SPI delay
   counters` message + novatek firmware download success + touch events.
