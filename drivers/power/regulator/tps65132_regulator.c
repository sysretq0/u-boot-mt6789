// SPDX-License-Identifier: GPL-2.0-only
/*
 * TI TPS65132 split-rail LCD bias regulator
 */

#include <dm.h>
#include <dm/device-internal.h>
#include <dm/lists.h>
#include <i2c.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <power/regulator.h>

#include "regulator_common.h"

#define TPS65132_REG_VPOS	0x00
#define TPS65132_REG_VNEG	0x01
#define TPS65132_REG_APPS	0x03
#define TPS65132_VOLTAGE_5V8	0x12

#define TPS65132_OUTP		0
#define TPS65132_OUTN		1

struct tps65132_plat {
	struct regulator_common_plat common;
	u32 rail;
	u32 min_uV;
};

static int tps65132_wake(struct udevice *dev)
{
	struct udevice *i2c = dev_get_parent(dev);
	int ret, i;

	for (i = 0; i < 5; i++) {
		ret = dm_i2c_reg_read(i2c, TPS65132_REG_VPOS);
		if (ret >= 0)
			return 0;
		if (ret != -ENXIO && ret != -ETIMEDOUT)
			return ret;
		mdelay(12);
	}

	return ret;
}

static int tps65132_write_rail(struct udevice *dev)
{
	struct tps65132_plat *plat = dev_get_plat(dev);
	struct udevice *i2c = dev_get_parent(dev);
	int ret;

	ret = tps65132_wake(dev);
	if (ret)
		return ret;

	ret = dm_i2c_reg_write(i2c, TPS65132_REG_APPS, 0);
	if (ret)
		return ret;

	if (plat->rail == TPS65132_OUTP)
		return dm_i2c_reg_write(i2c, TPS65132_REG_VPOS,
					TPS65132_VOLTAGE_5V8);

	return dm_i2c_reg_write(i2c, TPS65132_REG_VNEG,
				TPS65132_VOLTAGE_5V8);
}

static int tps65132_reg_set_enable(struct udevice *dev, bool enable)
{
	struct tps65132_plat *plat = dev_get_plat(dev);
	int ret;

	if (!enable)
		return regulator_common_set_enable(dev, &plat->common, false);

	ret = regulator_common_set_enable(dev, &plat->common, true);
	if (ret && ret != -EALREADY)
		return ret;

	return tps65132_write_rail(dev);
}

static int tps65132_reg_get_enable(struct udevice *dev)
{
	struct tps65132_plat *plat = dev_get_plat(dev);

	return regulator_common_get_enable(dev, &plat->common);
}

static int tps65132_reg_get_value(struct udevice *dev)
{
	struct tps65132_plat *plat = dev_get_plat(dev);

	return plat->min_uV;
}

static int tps65132_reg_set_value(struct udevice *dev, int uV)
{
	/* Fixed 5.8 V output; accept the regulator core's autoset request. */
	return 0;
}

static const struct dm_regulator_ops tps65132_regulator_ops = {
	.get_value	= tps65132_reg_get_value,
	.set_value	= tps65132_reg_set_value,
	.set_enable	= tps65132_reg_set_enable,
	.get_enable	= tps65132_reg_get_enable,
};

static int tps65132_reg_of_to_plat(struct udevice *dev)
{
	struct tps65132_plat *plat = dev_get_plat(dev);

	plat->rail = dev_get_driver_data(dev);
	plat->min_uV = dev_read_u32_default(dev, "regulator-min-microvolt", 0);

	return regulator_common_of_to_plat(dev, &plat->common, "enable-gpios");
}

static int tps65132_reg_probe(struct udevice *dev)
{
	struct tps65132_plat *plat = dev_get_plat(dev);
	struct dm_regulator_uclass_plat *uc_pdata = dev_get_uclass_plat(dev);

	/*
	 * The panel driver powers the rails up in order after LDO18 is stable,
	 * so do not let the regulator core autoset them from regulator-boot-on.
	 */
	if (uc_pdata) {
		uc_pdata->boot_on = false;
		uc_pdata->always_on = false;
	}

	return regulator_common_probe(dev, &plat->common);
}

extern U_BOOT_DRIVER(tps65132_regulator);

U_BOOT_DRIVER(tps65132_regulator) = {
	.name		= "tps65132_regulator",
	.id		= UCLASS_REGULATOR,
	.of_to_plat	= tps65132_reg_of_to_plat,
	.probe		= tps65132_reg_probe,
	.ops		= &tps65132_regulator_ops,
	.plat_auto	= sizeof(struct tps65132_plat),
	.flags		= DM_FLAG_PRE_RELOC,
};

static int tps65132_bind(struct udevice *dev)
{
	ofnode node;
	u32 rail = 0;
	int ret;

	ofnode_for_each_subnode(node, dev_ofnode(dev)) {
		const char *name = ofnode_get_name(node);
		struct udevice *child;

		ret = device_bind_with_driver_data(dev,
						   DM_DRIVER_GET(tps65132_regulator),
						   name, rail, node, &child);
		if (ret)
			return ret;
		/* The panel driver turns the rails on after LDO18 is stable. */
		dev_bic_flags(child, DM_FLAG_PROBE_AFTER_BIND);
		rail++;
	}

	return 0;
}

static const struct udevice_id tps65132_ids[] = {
	{ .compatible = "ti,tps65132" },
	{ }
};

U_BOOT_DRIVER(tps65132) = {
	.name		= "tps65132",
	.id		= UCLASS_MISC,
	.of_match	= tps65132_ids,
	.bind		= tps65132_bind,
	.flags		= DM_FLAG_PRE_RELOC,
};
