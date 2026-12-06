# Touch driver: implementation notes

Out-of-tree driver: [`kernel-source/touch-driver/`](../kernel-source/touch-driver/)
(Novatek NT36672A family over SPI, host-download firmware).

## Hardware

- Touch IC: Novatek NT36672A-family on QUP SPI (`4a88000.spi`, `spi0.0`)
- Reset GPIO: TLMM 103 (active low), IRQ: TLMM 93 rising
- Trim ID read at legacy address `0x1F64E` (`0a 00 00 72 66 03`) selects the
  `NT36672A_memory_map` (event buffer `0x21C00`, SWRST `0x3F0FE`,
  SPI_RD_FAST `0x3F310`)
- Vendor DT properties carried over: `spi-cs-clk-delay`, `novatek,swrst-n8-addr`,
  `novatek,spi-rd-fast-addr`

## Two non-obvious requirements (both fixed)

1. **All SPI writes must be full-duplex.** The GENI SPI controller on this SoC
   silently drops tx-only transfers, so page selects, SWRST, ENG_RST and
   firmware SRAM writes never reached the IC. Reads worked (full-duplex), which
   made the trim ID readable while everything else looked random. The driver
   therefore sends `tx_buf` + `rx_buf` in the same `spi_message`
   (`write_mode=3`, `page_fd=1`).
2. **The IRQ handler must not re-select the xdata page.** The vendor handler
   reads the event buffer from the currently selected page; re-issuing the page
   select before every read corrupts the stream (x/y stuck at 175).
   `event_skip_page=1` (default) reproduces the vendor behaviour.

## Working module parameters

```
options novatek_nt36xxx_spi trim_addr_new=0x1F64E read_skew=2 read_mode=1 \
    write_mode=3 page_fd=1 event_skip_page=1 selftest=0
```

Firmware: `nt33672d_xinli_novatek_ts_fw.bin` (139,264 B, NVT end marker) placed
in `/lib/firmware/`. Download uses host-download mode with hardware CRC;
on a successful boot the log shows `firmware download OK on attempt 1` and
`fw reset state INIT reached`.

## Debug parameters

`write_mode` (3 = full-duplex), `page_fd` (page select via full-duplex),
`read_mode`/`read_skew` (vendor read framing: tx + 1 dummy, data from rx[2]),
`trim_mode`/`trim_skew`, `event_mode`/`event_skew`, `page_mode`,
`spi_speed`, `spi_mode_bits` (SPI_LOOP for bus self-tests), `event_chunk`,
`spi_rd_fast_disable`, `fw_retry_max`, `dbg_dump`, `extra_regs`.

The driver registers a `panel-follower` so the touch IRQ is only enabled while
the DSI panel is active; `/etc/local.d/touch.start` loads it after the panel.
