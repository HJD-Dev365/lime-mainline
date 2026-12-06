// SPDX-License-Identifier: GPL-2.0-only
/*
 * lime-batt: minimal battery fuel-gauge for Xiaomi lime (SM6115 + PMI632)
 *
 * Mainline has no SMB5 charger/fuel-gauge driver for PMI632 yet, but the
 * PMI632 "adc5-lite" block already exposes the battery sense channels via IIO:
 *   vbat_sns, usb_in_v_div_16, usb_in_i_uv, chg_temp
 * This module polls those channels and exposes a standard power_supply so that
 * UPower/Phosh can display the battery icon, percentage and charging state.
 */

#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/workqueue.h>
#include <linux/fs.h>
#include <linux/file.h>
#include <linux/err.h>
#include <linux/delay.h>
#include <linux/mutex.h>
#include <linux/string.h>
#include <linux/array_size.h>

#define DRV_NAME	"lime-batt"

/* PMI632 ADC5-lite IIO channel files (processed values, uV/uA/tenths) */
#define IIO_DIR		"/sys/bus/iio/devices/iio:device1/"
#define IIO_VBAT	IIO_DIR "in_voltage_vbat_sns_input"
#define IIO_USB_V	IIO_DIR "in_voltage_usb_in_v_div_16_input"
#define IIO_USB_I	IIO_DIR "in_voltage_usb_in_i_uv_input"
#define IIO_CHG_TEMP	IIO_DIR "in_temp_chg_temp_input"

struct lime_batt {
	struct device *dev;
	struct power_supply *psy;
	struct delayed_work work;
	struct mutex lock;
	int voltage_uv;
	int usb_voltage_uv;
	int current_ua;
	int temp_tenths;
	int capacity;
	bool charging;
};

/* Simple Li-ion OCV -> capacity curve, tuned for a 3.87V nominal pack */
static const struct {
	int mv;
	int pct;
} lime_batt_curve[] = {
	{ 3300,   0 }, { 3450,   3 }, { 3550,   8 }, { 3600,  13 },
	{ 3650,  20 }, { 3700,  30 }, { 3750,  42 }, { 3800,  55 },
	{ 3850,  67 }, { 3900,  77 }, { 3950,  84 }, { 4000,  90 },
	{ 4050,  94 }, { 4100,  97 }, { 4150,  99 }, { 4200, 100 },
};

static int lime_batt_sysfs_read(const char *path, int *val)
{
	struct file *f;
	char buf[32];
	ssize_t n;
	loff_t pos = 0;
	int ret;

	f = filp_open(path, O_RDONLY, 0);
	if (IS_ERR(f))
		return PTR_ERR(f);

	n = kernel_read(f, buf, sizeof(buf) - 1, &pos);
	filp_close(f, NULL);
	if (n <= 0)
		return n ? (int)n : -EIO;

	buf[n] = '\0';
	ret = kstrtoint(strim(buf), 10, val);
	return ret;
}

static int lime_batt_capacity_from_uv(int uv)
{
	int mv = uv / 1000;
	int i;

	if (mv <= lime_batt_curve[0].mv)
		return 0;
	for (i = 1; i < ARRAY_SIZE(lime_batt_curve); i++) {
		int mv0 = lime_batt_curve[i - 1].mv, p0 = lime_batt_curve[i - 1].pct;
		int mv1 = lime_batt_curve[i].mv, p1 = lime_batt_curve[i].pct;

		if (mv <= mv1) {
			if (mv1 == mv0)
				return p1;
			return p0 + (p1 - p0) * (mv - mv0) / (mv1 - mv0);
		}
	}
	return 100;
}

static void lime_batt_update(struct work_struct *work)
{
	struct lime_batt *b = container_of(work, struct lime_batt, work.work);
	int v, usb_v, usb_i, t;

	if (lime_batt_sysfs_read(IIO_VBAT, &v))
		v = b->voltage_uv;
	if (lime_batt_sysfs_read(IIO_USB_V, &usb_v))
		usb_v = b->usb_voltage_uv;
	if (lime_batt_sysfs_read(IIO_USB_I, &usb_i))
		usb_i = b->current_ua;
	if (lime_batt_sysfs_read(IIO_CHG_TEMP, &t))
		t = b->temp_tenths;

	mutex_lock(&b->lock);
	b->voltage_uv = v;
	b->usb_voltage_uv = usb_v;
	b->current_ua = usb_i;
	b->temp_tenths = t;
	b->capacity = lime_batt_capacity_from_uv(v);
	/* charger input above ~4.0V means VBUS is present */
	b->charging = usb_v > 4000000;
	mutex_unlock(&b->lock);

	power_supply_changed(b->psy);
	schedule_delayed_work(&b->work, msecs_to_jiffies(10000));
}

static int lime_batt_get_property(struct power_supply *psy,
				  enum power_supply_property psp,
				  union power_supply_propval *val)
{
	struct lime_batt *b = power_supply_get_drvdata(psy);
	int ret = 0;

	mutex_lock(&b->lock);
	switch (psp) {
	case POWER_SUPPLY_PROP_STATUS:
		if (b->charging)
			val->intval = b->capacity >= 100 ? POWER_SUPPLY_STATUS_FULL
							 : POWER_SUPPLY_STATUS_CHARGING;
		else
			val->intval = POWER_SUPPLY_STATUS_DISCHARGING;
		break;
	case POWER_SUPPLY_PROP_CAPACITY:
		val->intval = b->capacity;
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		val->intval = b->voltage_uv;
		break;
	case POWER_SUPPLY_PROP_CURRENT_NOW:
		val->intval = b->charging ? b->current_ua : -b->current_ua;
		break;
	case POWER_SUPPLY_PROP_TEMP:
		val->intval = b->temp_tenths;
		break;
	case POWER_SUPPLY_PROP_TECHNOLOGY:
		val->intval = POWER_SUPPLY_TECHNOLOGY_LION;
		break;
	default:
		ret = -EINVAL;
	}
	mutex_unlock(&b->lock);
	return ret;
}

static enum power_supply_property lime_batt_props[] = {
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_CAPACITY,
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_CURRENT_NOW,
	POWER_SUPPLY_PROP_TEMP,
	POWER_SUPPLY_PROP_TECHNOLOGY,
};

static const struct power_supply_desc lime_batt_desc = {
	.name		= "battery",
	.type		= POWER_SUPPLY_TYPE_BATTERY,
	.properties	= lime_batt_props,
	.num_properties	= ARRAY_SIZE(lime_batt_props),
	.get_property	= lime_batt_get_property,
};

static int lime_batt_probe(struct platform_device *pdev)
{
	struct lime_batt *b;
	struct power_supply_config cfg = {};
	int ret;

	b = devm_kzalloc(&pdev->dev, sizeof(*b), GFP_KERNEL);
	if (!b)
		return -ENOMEM;
	b->dev = &pdev->dev;
	mutex_init(&b->lock);
	INIT_DELAYED_WORK(&b->work, lime_batt_update);

	cfg.drv_data = b;
	b->psy = devm_power_supply_register(&pdev->dev, &lime_batt_desc, &cfg);
	if (IS_ERR(b->psy))
		return dev_err_probe(&pdev->dev, PTR_ERR(b->psy),
				     "failed to register power supply\n");

	platform_set_drvdata(pdev, b);
	/* seed values, then poll periodically */
	lime_batt_update(&b->work.work);
	schedule_delayed_work(&b->work, msecs_to_jiffies(1000));

	dev_info(&pdev->dev, "battery monitor registered (vbat via PMI632 ADC)\n");
	return 0;
}

static void lime_batt_remove(struct platform_device *pdev)
{
	struct lime_batt *b = platform_get_drvdata(pdev);

	cancel_delayed_work_sync(&b->work);
}

static const struct of_device_id lime_batt_of_match[] = {
	{ .compatible = "lime,lime-batt" },
	{}
};
MODULE_DEVICE_TABLE(of, lime_batt_of_match);

static const struct platform_device_id lime_batt_id[] = {
	{ DRV_NAME },
	{}
};
MODULE_DEVICE_TABLE(platform, lime_batt_id);

static struct platform_driver lime_batt_driver = {
	.driver = {
		.name = DRV_NAME,
		.of_match_table = lime_batt_of_match,
	},
	.id_table = lime_batt_id,
	.probe = lime_batt_probe,
	.remove = lime_batt_remove,
};

static struct platform_device *lime_batt_pdev;

static int __init lime_batt_init(void)
{
	int ret;

	lime_batt_pdev = platform_device_register_simple(DRV_NAME, -1, NULL, 0);
	if (IS_ERR(lime_batt_pdev))
		return PTR_ERR(lime_batt_pdev);

	ret = platform_driver_register(&lime_batt_driver);
	if (ret) {
		platform_device_unregister(lime_batt_pdev);
		return ret;
	}
	return 0;
}

static void __exit lime_batt_exit(void)
{
	platform_driver_unregister(&lime_batt_driver);
	platform_device_unregister(lime_batt_pdev);
}

module_init(lime_batt_init);
module_exit(lime_batt_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Battery monitor for Xiaomi lime (SM6115/PMI632) via IIO ADC");
MODULE_AUTHOR("lime mainline port");
