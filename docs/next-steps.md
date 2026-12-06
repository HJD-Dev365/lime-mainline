# Next steps / roadmap

## Known issues

### Display brightness (open)

`/sys/class/backlight/backlight` exists (pwm-backlight on PM6125 LPG channel 0,
enable GPIO 99) and the PWM duty cycle follows brightness requests, but the
panel brightness does not change on hardware. The real backlight control path is
therefore not this PWM (likely PMI632 WLED or a DSI command). Needs a driver
and/or DTS fix, verified on hardware.

### WPA3-only Wi-Fi (open)

The WCN3990/ath10k firmware rejects the SAE handshake
(`denied authentication (status 15)`), so WPA3-only hotspots do not connect.
WPA2 networks work (including campus captive portals, authenticated in Epiphany).
Options: firmware/driver SAE work, or use a WPA2 hotspot.

### Boot splash (improve)

The boot image already enables plymouth (`splash` cmdline) and the
`pmos-spin` animation shows, but the display spends ~15 s on the bootloader's
`simpledrm` framebuffer (white screen) before msm initializes. Ideas: disable
simpledrm, or start the splash only after the msm DRM card is up.

### Audio (not started)

Mainline support requires:

- WCD9375 codec (driver exists in tree) wired over **SoundWire**
  (`qcom,soundwire-*` controller driver exists),
- an SM6115 **machine driver** (LPASS/Q6AFE + Q6ASM are already described in
  `sm6115.dtsi`, and the ADSP firmware boots on this device),
- DTS sound card + UCM configuration.

### Camera / sensors / modem / telephony (not started)

Out of scope for now; help welcome.

## Upstreaming

- Novatek NT36672A SPI driver (currently out-of-tree, `kernel-source/touch-driver/`)
- `lime_batt` battery gauge module (`kernel-source/lime-batt/`)
- Device tree (`sm6115-xiaomi-lime.dts`)

## How to help

- Test on other `lime` panel/PMIC variants (NT36672D Xinli/Tianma, FT8719).
- Logic-analyzer captures of the vendor touch driver during firmware download
  would allow further protocol verification.
- Audio knowledge (WCD937x + SoundWire on SM6115) is the biggest missing piece.
