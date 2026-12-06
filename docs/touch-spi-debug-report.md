# Mainline Linux on Xiaomi Redmi Note 9 4G ("lime", SM6115): status + a Novatek NT36672A SPI puzzle

**TL;DR** — We have postmarketOS (Nura) booting on the Redmi Note 9 4G with working display,
USB networking and a patched kernel. The Novatek NT36672A touchscreen driver (ported from the
mainline nt36xxx RFC series + vendor source) probes correctly and registers an input device,
the on-chip firmware download is the last missing piece: every SPI **write** to the IC is
silently dropped while `trim` reads work perfectly. We would like input from anyone with
WCN3990/NT36xxx/GENI-SPI experience.

## Hardware / software

- Xiaomi Redmi Note 9 4G, codename `lime`, SoC SM6115 (Snapdragon 662), UFS, 1080x2340.
- Display: NT36672D Xinli v2 DSI panel (works with a mainline panel driver), backlight PM6125 LPG.
- Touch: Novatek NT36672A, SPI on `spi@4a88000` (GENI QUP SE2), IRQ GPIO93, reset GPIO103,
  host-download firmware (vendor trim table reports `hw_crc = 1`), firmware file
  `nt33672d_xinli_novatek_ts_fw.bin` (139264 bytes) extracted from the stock `vendor` partition.
- Kernel: Linux 7.2.3 (postmarketOS `linux-nura-qcom-sm61x5`), arm64, `CONFIG_SPI_QCOM_GENI=y`.
- Userspace: postmarketOS/Nura, openrc.

## What already works

- postmarketOS boots from UFS, rootfs on `userdata`, USB CDC-NCM networking + SSH.
- Display (panel + backlight + fbcon) works; we load `msm` 20 s after boot to avoid a DSI
  command-DMA timeout that happens when the DRM driver initialises too early.
- Touch driver probes: chip detected as `NT36672A` (trim ID `0a 00 00 72 66 03` from the legacy
  trim address `0x1F64E`), input device `nt36xxx_spi_0` created, IRQ wired, firmware file parsed
  into ILM/DLM/Header/Overlay partitions (17 partitions, FW_VER 0x0A/0xF5 check passes).

## The puzzle

### Reads are fine only for the trim area

Using a standalone raw-SPI probe module (bypassing the touch driver), with the vendor-equivalent
framing (`page select [0xFF, (addr>>15)&0xff, (addr>>7)&0xff]`, then a full-duplex transfer whose
payload starts at `rx[2]`):

- `0x1F64E` (trim) — **stable and correct**: `ff ff 0a 00 00 72 66 03` every time.
- `0x2F000`, `0x3F10D`, `0x21C00`, `0x00000` (SRAM / registers / event page) — reads are
  **not repeatable**: four identical reads of the same address/configuration return four
  different byte sequences (sometimes all `0xff`, sometimes a "sliding window" of a stream).
- Reading the same address twice in a row through the driver's regmap path shows the same
  behaviour.

### Writes never stick

- Writing an 8-byte pattern to SRAM `0x2F000` (4 different framing styles: page-select + data as
  two transfers, one `spi_message` with CS held, one combined transfer, and the regmap path;
  with/without 0..2 ms delays after page-select) — read-back never matches.
- Writing `BOOT_RDY(0x3F10D)=0x01` then reading it back — returns garbage.
- The GENI `SE_SPI_DELAY_COUNTERS (0x278)` register was programmed exactly like the vendor
  Android kernel does (`cs_clk_delay=200 << 10`, `inter_words_delay=0`), including via a direct
  read-modify-write from the touch driver and via `devmem`-style probes — no change. SPI clock
  1/4/9.6 MHz, SPI mode 0 and 3 — identical (deterministic) results, so it does not look like a
  signal-integrity problem.

### What we have ruled out

- DTS SPI bus pinctrl (this was the original "SPI returns all 0x00" bug; fixed, `qup2` on
  gpio6/7/71 + CS gpio80 with drive-strength 8 / bias-disable).
- DMA-unsafe buffers (all buffers moved to `kmalloc(..., GFP_DMA)`).
- Wrong chip select (vendor driver itself forces `chip_select = 0`).
- Missing regulators: `vdd-0.8-cx-mx` (L8), `vdd-1.8-xo` (L16), `vdd-1.3-rfa` (L17),
  `vdd-3.3-ch0/1` (L23) are present and now marked `regulator-always-on` (previously the kernel
  turned them off after boot).
- Firmware file: parses correctly, matches the vendor's bin header layout, FW version check ok.
- The IC is not a built-in-firmware variant: skipping firmware download leaves it in bootloader
  mode with an empty/incorrect event buffer (`XX 0a 0a ff ff ...`), so the host download step is
  definitely needed.

## Candidate explanations we would like feedback on

1. **GENI SPI controller behaviour vs the vendor `spi-geni-qcom` driver** — vendor has
   `cs_clk_delay`/`inter_words_delay` (we replicated the register), GSI mode, `cs demux`,
   pre/post command delays. Could the mainline GENI driver's FIFO/DMA path or CS assert timing
   make the IC drop the address/page-select byte for `spi_write()` but not for the read path?
2. **Bootloader mode handshake** — the IC requires `SWRST_N8(0x3F0FE)=0x69` to enter its
   bootloader; we do write that (and `SPI_RD_FAST(0x3F310)` handling), but if that write is also
   being dropped, the IC may never enter download mode. Is there a mandatory delay/handshake
   (e.g. `tBRST2FR`, a specific CS toggle, or an extra dummy byte) that we are missing?
3. **Write framing** — is the address byte for writes really `(addr & 0x7f) | 0x80` for this
   variant, or does the host-download bootloader use a different write command (e.g. a 4-byte
   command, or `0x80` OR-ed into the page bytes)?
4. If someone has a **logic analyser capture of the stock Android kernel** talking to a
   host-download NT36672A (page select + SRAM write + BOOT_RDY + reset-complete polling), that
   alone would settle it.

## Where to look

- Mainline nt36xxx RFC: https://lore.kernel.org/b4-sent/20241015-nt36xxx-v1-0-3919d0bffee6@gmail.com/T/
  (driver supports NT36672A/NT36675/NT36525/NT36676F/NT36772; tested on a **flash-based** NT36675,
  not on a host-download part).
- Reference driver used here: https://github.com/99degree/linux/tree/nt36xxx and the Xiaomi
  vendor source `MiCode/Xiaomi_Kernel_OpenSource`, branch `lime-q-oss`
  (`drivers/input/touchscreen/NT36672A/` and `drivers/spi/spi-geni-qcom.c`).
- Our kernel changes (work in progress, not yet upstream-friendly): panel driver, backlight,
  touch node + SPI pinctrl in `sm6115-xiaomi-lime.dts`, and a Novatek SPI driver under
  `drivers/input/touchscreen/novatek/`.

## Extra data (for anyone who wants to dig)

- Trim read (raw): `rx = ff ff 0a 00 00 72 66 03` for a 6-byte payload (payload starts at `rx[2]`).
- Reading `0x3F10D` repeatedly (byte-identical configuration, 8-byte payload): eight completely
  different results, e.g. `ff ff ff 0f f0 10 24 04`, `98 ff ff a1 08 a7 87 98`, `00 00 a7 87
  98 ff ff a0 04 a7`, ...
- After any write attempt the same read returns yet another stream, and after several attempts
  even the trim read returns zeros until the device is fully power-cycled — i.e. our writes do
  reach *something*, but not the intended address/register.
- `spi-cs-clk-delay = <200>` / `spi-inter-words-delay = <0>` are in the vendor DT node for the
  touch IC (`novatek@1`), and the vendor SPI driver writes them to `SE_SPI_DELAY_COUNTERS`.

We would be happy to test patches, run debug modules, and provide more dmesg/hex dumps.

---

## Update: GPIO bit-bang probing (new evidence)

To rule out the GENI controller, we added a temporary DT node and a kernel module that drives the
four QUP2 pins as plain GPIOs and implements SPI in software.

**Confirmed bus mapping** (QUP2 SE2, 9.6 MHz nominal, SPI mode 0, sample on rising edge):

| signal | GPIO |
|--------|------|
| SCLK   | GPIO71 |
| MOSI   | GPIO7  |
| MISO   | GPIO6  |
| CS0    | GPIO80 |

With this bit-banged master:

- A trim read at `0x1F64E` works **8 out of 8 times and is stable**:
  `rx[2..7] = 0a 00 00 72 66 03` (same payload framing as vendor: page select, then a transfer
  where the payload starts at `rx[2]`).
- Every other page/address returns either a stable `0xFF` (fresh boot, before any write) or
  **non-repeatable bytes** after any write attempt; the bytes look like a sliding window over
  some internal buffer.
- Page-select encoding tests: only `[0xFF, 0x03, 0xEC]` + command byte `0x4E` produces stable
  data; all alternative encodings (byte order swapped, (addr>>16)/(addr>>8), etc.) return random
  bytes (i.e. MISO is not driven).
- Register write/read pairs (`BOOT_RDY 0x3F10D`, `SWRST_N8 0x3F0FE`, `BLD_CRC_EN 0x3F30E`) never
  read back the written value. A write typically makes the next few reads return a moving stream,
  after which reads go back to `0xFF`.
- A vendor-like initialisation sequence (write `ENG_RST 0x7FFF80 = 0x5A` while the hardware reset
  line is asserted, release reset, then `SWRST_N8 0x3F0FE = 0x69`, then `SPI_RD_FAST 0x3F310 = 0`)
  does not change the behaviour.

**Interpretation**: the bus itself is not the problem — the same failure pattern appears with two
completely independent SPI masters (GENI and bit-bang), and bit-bang reproduces the trim ID
exactly. The remaining issue is that the IC does not expose its xdata/bootloader interface; our
writes appear to be ignored. This suggests either a missing "enter bootloader/download mode"
handshake, or a different write-command encoding for the host-download variant.

**Next step that would settle it**: a logic-analyser capture (8-channel, 24 MHz is enough) of the
stock Android kernel talking to this IC during its firmware download. That shows the exact
bootloader-entry writes and write framing; with that, the bit-bang master can reproduce them.

---

## UPDATE 2026-12-06 — RESOLVED ✅

The NT36672A touchscreen is now working on mainline. Two independent root
causes were found and fixed:

### 1. GENI SPI silently drops tx-only transfers

On this SoC (SM6115) the Qualcomm GENI SPI controller silently discards
transmit-only transfers, so every vendor-style write (page select, SWRST_N8,
ENG_RST, firmware SRAM writes) had **no effect**. Reads are full-duplex
(tx+rx in one spi_message) and worked — which is exactly why the trim ID
could be read while every register/event-buffer read looked random and the
firmware download always ended with `RESET_COMPLETE` never reached (-16).

Verified with an SPI loopback test (`SPI_LOOP`): loopback reads return exactly
the transmitted bytes, proving the controller framing is otherwise correct.

**Fix:** perform all writes as full-duplex transfers (attach an rx buffer to
the same spi_message): new module parameters `write_mode=3` (combined page
select + data, full-duplex) and `page_fd=1` (page select itself full-duplex).

### 2. Re-issuing the xdata page select inside the IRQ handler corrupts the event stream

The vendor IRQ handler reads the event buffer **without** re-selecting the
xdata page (the page is set once during init and left alone). Our driver was
sending the `FF hi mid` page-select command before every event-buffer read,
which corrupted the stream: status bytes looked random and x/y stayed at
175/175 even while touching.

**Fix:** `event_skip_page=1` (now the default) — read the event buffer without
a per-IRQ page select.

### Verification

- Firmware download: `fw reset state INIT reached` / `firmware download OK`
- Input device `nt36xxx_spi_0` registered, IRQ 164 count grows with touches
- Coordinates match the screen: top-left ≈ (78, 90), top-right ≈ (967, 102)
- Multi-touch slots / pressure / touch-major data present
- Auto-load at boot works: `/etc/local.d/touch.start` (waits for spi0.0,
  sleeps 20 s, `modprobe novatek_nt36xxx_spi`), module built as v21.

Working module parameters:
```
options novatek_nt36xxx_spi trim_addr_new=0x1F64E read_skew=2 read_mode=1 \
    write_mode=3 page_fd=1 event_skip_page=1 selftest=0
```

Note: the kernel VT console blanking disables the panel (and, via the
panel-follower, the touch IRQ), so `/etc/local.d/display.start` now runs
`printf "\033[9;0]" > /dev/tty0` to keep the panel on.
