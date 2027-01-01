// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek keypad matrix button driver
 *
 * Polls the active-low key bits in KPD_MEM1..5 and exposes each entry in the
 * standard "linux,keymap" property as a UCLASS_BUTTON device. This allows the
 * generic button-to-keyboard bridge to map phone keys for boot menus.
 */

#include <button.h>
#include <clk.h>
#include <dm.h>
#include <dm/device_compat.h>
#include <dm/lists.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <asm/io.h>
#include <dt-bindings/input/linux-event-codes.h>
#include <linux/bitops.h>

#define KPD_MEM1_OFS		0x04
#define KPD_DEBOUNCE		0x18
#define KPD_DEBOUNCE_MASK	GENMASK(13, 0)
#define KPD_SEL			0x20
#define KPD_SEL_DOUBLE_KP_MODE	BIT(0)
#define KPD_SEL_COL		GENMASK(15, 10)
#define KPD_SEL_ROW		GENMASK(9, 4)
#define KPD_SEL_COLMASK(c)	GENMASK((c) + 9, 10)
#define KPD_SEL_ROWMASK(r)	GENMASK((r) + 3, 4)
#define KPD_SINGLE_COLS		9
#define KPD_DOUBLE_COLS		13

struct mtk_kpd_btn_plat {
	u32 bit;
	u32 code;
};

struct mtk_kpd_btn_priv {
	void __iomem *base;
	struct clk clk;
	u32 bit;
	u32 code;
};

static enum button_state_t mtk_kpd_btn_get_state(struct udevice *dev)
{
	struct mtk_kpd_btn_priv *priv = dev_get_priv(dev);
	u16 val;

	if (!priv->base)
		return BUTTON_OFF;

	val = readw(priv->base + KPD_MEM1_OFS + (priv->bit / 16) * 4);

	/* KPD matrix bits are active-low: 0 = pressed, 1 = released */
	return (val & BIT(priv->bit % 16)) ? BUTTON_OFF : BUTTON_ON;
}

static int mtk_kpd_btn_get_code(struct udevice *dev)
{
	struct mtk_kpd_btn_priv *priv = dev_get_priv(dev);

	return priv->code;
}

static int mtk_kpd_hw_init(struct udevice *dev, struct mtk_kpd_btn_priv *priv)
{
	u32 debounce, keys_per_group, rows, cols, val;
	int ret;

	priv->base = dev_read_addr_ptr(dev);
	if (!priv->base)
		return -EINVAL;

	ret = clk_get_by_name(dev, "kpd", &priv->clk);
	if (ret)
		return ret;

	ret = clk_enable(&priv->clk);
	if (ret)
		return ret;

	ret = dev_read_u32(dev, "keypad,num-rows", &rows);
	if (ret || !rows)
		return -EINVAL;

	ret = dev_read_u32(dev, "keypad,num-columns", &cols);
	if (ret || !cols)
		return -EINVAL;

	debounce = dev_read_u32_default(dev, "debounce-delay-ms", 16);
	if (debounce > 256)
		return -EINVAL;

	keys_per_group = dev_read_u32_default(dev, "mediatek,keys-per-group", 1);
	if (keys_per_group != 1 && keys_per_group != 2)
		return -EINVAL;

	writel((debounce * (1 << 5)) & KPD_DEBOUNCE_MASK,
	       priv->base + KPD_DEBOUNCE);

	val = readl(priv->base + KPD_SEL);
	val &= ~(KPD_SEL_DOUBLE_KP_MODE | KPD_SEL_ROW | KPD_SEL_COL);
	if (keys_per_group == 2)
		val |= KPD_SEL_DOUBLE_KP_MODE;
	val |= KPD_SEL_ROWMASK(rows) | KPD_SEL_COLMASK(cols);
	writel(val, priv->base + KPD_SEL);

	return 0;
}

static int mtk_kpd_btn_probe(struct udevice *dev)
{
	struct mtk_kpd_btn_priv *priv = dev_get_priv(dev);
	struct mtk_kpd_btn_plat *plat = dev_get_plat(dev);
	struct button_uc_plat *uc_plat = dev_get_uclass_plat(dev);
	struct mtk_kpd_btn_priv *parent_priv;

	/* Top-level controller node carries no label */
	if (!uc_plat->label)
		return mtk_kpd_hw_init(dev, priv);

	parent_priv = dev_get_priv(dev_get_parent(dev));
	if (!parent_priv)
		return -EINVAL;

	priv->base = parent_priv->base;
	if (!priv->base)
		return -EINVAL;

	priv->bit = plat->bit;
	priv->code = plat->code;

	return 0;
}

static int mtk_kpd_btn_bind(struct udevice *parent)
{
	u32 keys_per_group, rows, cols, *keymap;
	int size, count, i, ret = 0;

	/* Child key devices have no DT node */
	if (!ofnode_valid(dev_ofnode(parent)))
		return 0;

	ret = dev_read_u32(parent, "keypad,num-rows", &rows);
	if (ret || !rows)
		return -EINVAL;

	ret = dev_read_u32(parent, "keypad,num-columns", &cols);
	if (ret || !cols)
		return -EINVAL;

	size = dev_read_size(parent, "linux,keymap");
	if (size <= 0 || (size % sizeof(u32)))
		return 0;

	keys_per_group = dev_read_u32_default(parent, "mediatek,keys-per-group", 1);
	if (keys_per_group != 1 && keys_per_group != 2)
		return -EINVAL;

	count = size / sizeof(u32);
	keymap = malloc(size);
	if (!keymap)
		return -ENOMEM;

	ret = dev_read_u32_array(parent, "linux,keymap", keymap, count);
	if (ret)
		goto out;

	for (i = 0; i < count; i++) {
		u32 row = (keymap[i] >> 24) & 0xff;
		u32 col = (keymap[i] >> 16) & 0xff;
		u32 code = keymap[i] & 0xffff;
		struct button_uc_plat *uc_plat;
		struct mtk_kpd_btn_plat *plat;
		struct udevice *dev;
		char name[24];
		char *label;

		if (row >= rows || col >= cols) {
			ret = -EINVAL;
			goto out;
		}

		snprintf(name, sizeof(name), "kpd-r%u-c%u", row, col);
		label = strdup(name);
		if (!label) {
			ret = -ENOMEM;
			goto out;
		}

		ret = device_bind_driver_to_node(parent, "mtk_kpd_btn",
						 label, ofnode_null(), &dev);
		if (ret) {
			free(label);
			goto out;
		}

		plat = dev_get_plat(dev);
		plat->bit = (keys_per_group == 2) ?
			    (row * KPD_DOUBLE_COLS + col * 2) :
			    (row * KPD_SINGLE_COLS + col);
		plat->code = code;

		uc_plat = dev_get_uclass_plat(dev);
		uc_plat->label = label;
	}

out:
	free(keymap);
	return ret;
}

static const struct button_ops mtk_kpd_btn_ops = {
	.get_state	= mtk_kpd_btn_get_state,
	.get_code	= mtk_kpd_btn_get_code,
};

static const struct udevice_id mtk_kpd_btn_ids[] = {
	{ .compatible = "mediatek,mt6779-keypad" },
	{ }
};

U_BOOT_DRIVER(mtk_kpd_btn) = {
	.name		= "mtk_kpd_btn",
	.id		= UCLASS_BUTTON,
	.of_match	= mtk_kpd_btn_ids,
	.bind		= mtk_kpd_btn_bind,
	.probe		= mtk_kpd_btn_probe,
	.ops		= &mtk_kpd_btn_ops,
	.plat_auto	= sizeof(struct mtk_kpd_btn_plat),
	.priv_auto	= sizeof(struct mtk_kpd_btn_priv),
};
