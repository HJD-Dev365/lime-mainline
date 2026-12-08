# Display backlight: TI LM36923 over I2C1 — WORKING (2026-12-08)

## Result

Backlight is fully controllable on the pmOS 7.2.3 kernel.  Confirmed on
hardware by the device owner: sweeping brightness changes the panel
brightness.

- `/sys/class/backlight/backlight` (max 255, default 190)
- `/sys/class/leds/lm36923:backlight` (raw LED interface)
- Modules `leds-lm3692x` + `led_bl` autoload at boot (of modalias)

## Hardware identification

The backlight is **not** the PM6125 LPG PWM.  Vendor DTB has:

```
lm36923@36 {
    compatible = "ti,lm36923";
    reg = <0x36>;
};
```

on QUP SE1 (`i2c@4a84000`, mainline `i2c1`), next to PM8008, WSA8815 and
SMB1355.  The upstream `sm6115-xiaomi-lemon.dts` (global Redmi 9T) uses
exactly this controller.

Previous wrong setup (pwm-backlight on PM6125 LPG, enable GPIO 99) had the
PWM running with duty changing, GPIO 99 high, yet brightness never changed.

## DTS change (sm6115-xiaomi-lime.dts)

```dts
/ {
	backlight: backlight {
		compatible = "led-backlight";
		leds = <&led_backlight>;
		brightness-levels = <255>;
		default-brightness-level = <190>;
	};
};

&i2c1 {
	status = "okay";

	led-controller@36 {
		compatible = "ti,lm36923";
		reg = <0x36>;

		enable-gpios = <&tlmm 99 GPIO_ACTIVE_HIGH>;
		ti,ovp-microvolt = <29000000>;

		#address-cells = <1>;
		#size-cells = <0>;

		led_backlight: led@0 {
			reg = <0>;
			label = "backlight";
			linux,default-trigger = "backlight";
		};
	};
};
```

**Important:** the `led_backlight` label must be on the `led@0` child, not on
`led-controller@36` — `led-backlight` resolves `leds` via the LED class
device's OF node, and pointing at the controller node makes the backlight
driver defer forever (panel then also fails to probe -> white screen).

## Modules (built against the shipped 7.2.3 config)

- `CONFIG_LEDS_LM3692X=m`  -> `leds-lm3692x.ko`
- `CONFIG_BACKLIGHT_LED=m` -> `led_bl.ko`

Both installed in `/lib/modules/7.2.3-sm61x5/kernel/...`, `depmod -a` run,
and they autoload at boot.

## Boot image

`pmos-boot-backlight-lm36923-v3.img` (7.2.3 kernel + fixed DTB + original
ramdisk) is the working image.

## Flashing notes

- Do **not** `dd` to `/dev/sde49` while the system is shutting down/hung
  (previous hang: dd+sync blocked because OpenRC was already in `shutdown`
  runlevel; had to hard power cycle).  Prefer `fastboot flash boot`.
- From a healthy running system `dd if=... of=/dev/sde49 bs=4M conv=fsync`
  worked fine.
