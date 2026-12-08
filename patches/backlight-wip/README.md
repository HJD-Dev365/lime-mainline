# Display backlight: TI LM36923 over I2C1 (2026-12-08)

## Finding

The device backlight is **not** driven by the PM6125 LPG PWM.  The vendor DTB
contains an I2C node:

```
lm36923@36 {
    compatible = "ti,lm36923";
    reg = <0x36>;
};
```

on QUP SE1 (`i2c@4a84000`, mainline `i2c1`), next to PM8008, WSA8815 and
SMB1355.  The upstream `sm6115-xiaomi-lemon.dts` (the global Redmi 9T, same
board family) already implements exactly this:

```
&i2c1 {
    status = "okay";
    lm36923_bl: led-controller@36 {
        compatible = "ti,lm36923";
        reg = <0x36>;
        pinctrl-0 = <&lm3692x_bl_active>;
        pinctrl-names = "default";
        enable-gpios = <&tlmm 99 GPIO_ACTIVE_HIGH>;
        ti,ovp-microvolt = <29000000>;
        #address-cells = <1>;
        #size-cells = <0>;
        led_backlight: led@0 { reg = <0>; label = "backlight"; ... };
    };
};

backlight_dsi: backlight-dsi {
    compatible = "led-backlight";
    leds = <&led_backlight>;
    brightness-levels = <255>;
    default-brightness-level = <190>;
};
```

Symptom with the previous (wrong) pwm-backlight setup: the PWM was running
(verified in /sys/kernel/debug/pwm: enabled, duty changing 0..100%), TLMM
GPIO 99 was high, but panel brightness never changed -> PWM path is not
wired on this board.

## DTS change made (sm6115-xiaomi-lime.dts)

- removed `pwm-backlight` + `pm6125_lpg` enable
- added `led-backlight` node referencing `led_backlight`
- added `&i2c1` with `ti,lm36923` at 0x36, `enable-gpios = <&tlmm 99>`,
  `ti,ovp-microvolt = <29000000>`, child `led@0 { reg = <0>; label =
  "backlight"; linux,default-trigger = "backlight"; }`

## Modules

Kernel config of the shipped 7.2.3 kernel lacks these; built as modules
against the running config and installed into `/lib/modules/7.2.3-sm61x5`:

- `CONFIG_LEDS_LM3692X=m`  -> `leds-lm3692x.ko`
- `CONFIG_BACKLIGHT_LED=m` -> `led_bl.ko`

## Status / blockers

The new DTB image (`pmos-boot-backlight-lm36923-v2.img`) was prepared but
flashing by `dd` to `/dev/sde49` from the running system hung (UFS write
I/O blocked; sync/reboot then stuck - had to hard power cycle).  Flash it
with **fastboot** instead:

```
fastboot flash boot pmos-boot-backlight-lm36923-v2.img
```

Then: `modprobe led_bl leds-lm3692x`, check
`/sys/class/backlight/backlight/max_brightness` == 255 and sweep brightness.
