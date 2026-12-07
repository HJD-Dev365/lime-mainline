# Bluetooth work-in-progress (WCN3990 on SM6115) — 2026-12-07

## Status: controller detected, firmware downloads, HCI reset times out

The vendor DTB wires the WCN3990 Bluetooth side to the **4-wire GENI UART
se3** (`serial@4a8c000`), with `BT_EN` on TLMM GPIO 87 and four PM6125 rails:

| supply | vendor rail | pm6125 label in mainline DTS | voltage |
|---|---|---|---|
| vddio | LDOA9 | `pm6125_l9a` | 1.8 V |
| vddxo | LDOA16 | `pm6125_l16a` | 1.8 V |
| vddrf | LDOA23 | `pm6125_l23a` | 3.0–3.31 V |
| vddch0 | LDOA17 | `pm6125_l17a` | 1.304 V |

Mainline also needs the qcom-geni-serial aliases (`serial0`, `hsuart0`)
or the UART probe fails with "Invalid line -19", plus LPI/TLMM pin muxing
for the 4-wire UART (GPIO 8/9/10/11, function `qup3`).

With `sm6115-lime-bt.dtsi` the kernel gets all the way to:

```
Bluetooth: hci0: QCA Product ID   :0x0000000f
Bluetooth: hci0: QCA SOC Version  :0x40070120
Bluetooth: hci0: QCA ROM Version  :0x00000102
Bluetooth: hci0: QCA Patch Version:0x00000001
Bluetooth: hci0: QCA Downloading qca/hmtnv20.b10f
Bluetooth: hci0: QCA setup on UART is completed
Bluetooth: hci0: Opcode 0x0c03 failed: -110      <-- HCI reset times out
```

So: UART works, `hci0` exists, patch + NVM firmware (`qca/hmtbtfw20.tlv`,
`qca/hmtnv20.b10f`, present in the pmOS firmware package) download
successfully, and the 3 Mbaud switch happens (TLV transfers become 10x
faster). Remaining issue is the HCI reset after setup — likely a
flow-control / chip-enable line state issue (WCN3990 usually needs
`qcom,bt-sw-ctrl-gpio` to stay asserted, and RTS/CTS handling differs
between BLSP and GENI UARTs).

`firmware-name` in DT must NOT contain the `qca/` prefix — the driver adds
it itself (otherwise it requests `qca/qca/...`).

## Test images (boot images with the same kernel)

- `pmos-boot-testA11-bt3m.img` — CAMSS + BT DTS, 3 Mbaud, RX pull-up

## Next ideas

1. Check `qcom,bt-sw-ctrl-gpio` polarity/timing and try keeping it asserted.
2. Try `max-speed = <3200000>` (matches other wcn3990 boards) and check the
   GENI baud-rate divider.
3. Verify host CTS/RTS: geni-serial enables HW flow control only when
   CRTSCTS is set (serdev does this), but the BT chip may need RFR handling.
4. Compare against a working GENI + wcn3990 board (sc7180 trogdor has
   BT on a 4-wire GENI UART with the same `qcom,wcn3990-bt` node).
