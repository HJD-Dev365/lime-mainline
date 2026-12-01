# Issue: NT36672A (host-download, hw_crc=1) — firmware download fails on Xiaomi lime (SM6115)

Hi George,

We are porting mainline Linux to the Xiaomi Redmi 9T / Redmi Note 9 4G (`lime`,
SM6115). Your nt36xxx driver was used as the basis for the touch driver, and it works
far enough to identify the chip and register an input device, but the firmware
download for the host-download variant fails and we cannot figure out the bootloader
handshake. Any hint would be very welcome.

## Device / chip

- Xiaomi Redmi 9T (lime), SM6115, SPI touch on QUP2 SE2 (`spi@4a88000`), CS0,
  IRQ GPIO93, reset GPIO103.
- Trim read at the legacy address `0x1F64E` returns `0a 00 00 72 66 03`
  (driver reports `TI=036672`, mapid=2, **hw_crc=1**, i.e. host-download part).
- Vendor firmware file: `nt33672d_xinli_novatek_ts_fw.bin` (139264 bytes, extracted
  from the stock `vendor` partition). The bin parses into the expected 17 partitions
  (ILM/DLM/Header/Overlay), FW_VER 0x0A / ~0xF5 checks out.

## What works

- Probe, chip identification, input device registration, IRQ.
- Trim/ID reads are perfectly stable and correct.

## What fails

- Every other xdata access is broken:
  - fresh boot, before any write: reads of SRAM/registers/event page return `0xFF`;
  - after any write attempt, subsequent reads return non-repeatable "sliding window"
    bytes;
  - write/read pairs on `BOOT_RDY (0x3F10D)`, `SWRST_N8 (0x3F0FE)`,
    `BLD_CRC_EN (0x3F30E)` never read back the written value.
- We replicated the vendor init flow (ENG_RST `0x7FFF80=0x5A` while reset asserted,
  release reset, `SWRST_N8=0x69`, `SPI_RD_FAST=0`) — no change.
- Crucially, a **GPIO bit-bang SPI master** on the same pins (SCLK=GPIO71, MOSI=GPIO7,
  MISO=GPIO6, CS=GPIO80, confirmed by finding the trim ID) shows the *same*
  behaviour, so the used Linux SPI controller (GENI) is not the cause.

So we suspect our bootloader-entry sequence or the write framing for the
host-download variant is wrong, or there is an extra unlock/handshake command we are
missing.

## Questions

1. Does your driver / do you have any experience with **host-download** (hw_crc=1)
   NT36672A parts? The mainline RFC was tested on a flash-based NT36675.
2. Is the vendor `nvt_bootloader_reset()` (SWRST_N8=0x69 + SPI_RD_FAST=0) sufficient to
   enter the download mode, or does the host-download bootloader need an additional
   command/sequence before SRAM writes are accepted?
3. Is the write frame for SRAM really `page select [0xFF,(addr>>15),(addr>>7)]` then
   `[(addr & 0x7f) | 0x80, payload...]`, or is there a different encoding for the
   bootloader?
4. If anybody has a logic-analyser capture of the stock Android kernel downloading
   firmware to this IC, that would settle it immediately.

Full evidence, raw hex dumps, schema of our probe module and the porting notes:
https://github.com/HJD-Dev365/lime-mainline

Thanks!
