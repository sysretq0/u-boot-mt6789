// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek MT6358/MT6366 PMIC key button driver
 *
 * The PMIC reports debounced power and home key status in TOPSTATUS through
 * the parent MediaTek PMIC wrapper (pwrap) device.
 */

#include <button.h>
#include <dm.h>
#include <dm/device_compat.h>
#include <dm/lists.h>
#include <string.h>
#include <power/pmic.h>

#define MT6358_TOPSTATUS	0x28
#define MT6358_PWRKEY_BIT	1
#define MT6358_HOMEKEY_BIT	3

struct mtk_pmic_btn_plat {
	u32 bit;
};

struct mtk_pmic_btn_priv {
	struct udevice *pmic;
	u32 reg;
	u32 bit;
	u32 code;
};

static const struct udevice_id mtk_pmic_btn_ids[] = {
	{ .compatible = "mediatek,mt6358-keys" },
	{ .compatible = "mediatek,mt6366-keys" },
	{ }
};

static enum button_state_t mtk_pmic_btn_get_state(struct udevice *dev)
{
	struct mtk_pmic_btn_priv *priv = dev_get_priv(dev);
	int val;

	if (!priv->pmic)
		return BUTTON_OFF;

	val = pmic_reg_read(priv->pmic, priv->reg);
	if (val < 0)
		return BUTTON_OFF;

	/*
	 * The MT6358/MT6366 TOPSTATUS key bits are active-low: the bit is
	 * debounced low while the key is pressed.
	 */
	return (val & BIT(priv->bit)) ? BUTTON_OFF : BUTTON_ON;
}

static int mtk_pmic_btn_get_code(struct udevice *dev)
{
	struct mtk_pmic_btn_priv *priv = dev_get_priv(dev);

	return priv->code;
}

static int mtk_pmic_btn_probe(struct udevice *dev)
{
	struct mtk_pmic_btn_priv *priv = dev_get_priv(dev);
	struct mtk_pmic_btn_plat *plat = dev_get_plat(dev);
	struct button_uc_plat *uc_plat = dev_get_uclass_plat(dev);
	struct udevice *pmic;
	u32 code;
	int ret;

	if (!uc_plat->label)
		return 0;

	/* Key subnodes live under the PMIC "keys" node; its parent is pwrap */
	pmic = dev_get_parent(dev_get_parent(dev));
	if (!pmic || device_get_uclass_id(pmic) != UCLASS_PMIC)
		return -ENODEV;

	priv->pmic = pmic;
	priv->reg = MT6358_TOPSTATUS;
	priv->bit = plat->bit;

	ret = dev_read_u32(dev, "linux,keycodes", &code);
	if (ret)
		return ret;
	priv->code = code;

	return 0;
}

static int mtk_pmic_btn_bind(struct udevice *parent)
{
	ofnode node;
	int ret;

	dev_for_each_subnode(node, parent) {
		struct mtk_pmic_btn_plat *plat;
		struct button_uc_plat *uc_plat;
		struct udevice *dev;
		const char *name;

		if (!ofnode_is_enabled(node))
			continue;

		name = ofnode_get_name(node);
		if (strcmp(name, "power") && strcmp(name, "home"))
			continue;

		ret = device_bind_driver_to_node(parent, "mtk_pmic_btn",
						 name, node, &dev);
		if (ret)
			return ret;

		plat = dev_get_plat(dev);
		plat->bit = !strcmp(name, "power") ?
			    MT6358_PWRKEY_BIT : MT6358_HOMEKEY_BIT;

		uc_plat = dev_get_uclass_plat(dev);
		uc_plat->label = name;
	}

	return 0;
}

static const struct button_ops mtk_pmic_btn_ops = {
	.get_state	= mtk_pmic_btn_get_state,
	.get_code	= mtk_pmic_btn_get_code,
};

U_BOOT_DRIVER(mtk_pmic_btn) = {
	.name		= "mtk_pmic_btn",
	.id		= UCLASS_BUTTON,
	.of_match	= mtk_pmic_btn_ids,
	.bind		= mtk_pmic_btn_bind,
	.probe		= mtk_pmic_btn_probe,
	.ops		= &mtk_pmic_btn_ops,
	.plat_auto	= sizeof(struct mtk_pmic_btn_plat),
	.priv_auto	= sizeof(struct mtk_pmic_btn_priv),
};
