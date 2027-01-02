// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek Video Postmask support
 */

#include <dm/device.h>
#include <fdtdec.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>

#include "mtk_disp_comp.h"
#include "mtk_disp_postmask.h"

#define DISP_POSTMASK_EN	0x000
#define POSTMASK_EN		BIT(0)

#define DISP_POSTMASK_CFG	0x020
#define POSTMASK_RELAY_MODE	BIT(0)

#define DISP_POSTMASK_SIZE	0x030
#define DISP_POSTMASK_SIZE_HSIZE	GENMASK(28, 16)
#define DISP_POSTMASK_SIZE_VSIZE	GENMASK(12, 0)

void mtk_postmask_config(struct udevice *dev,
			 const struct display_timing *timing)
{
	u32 sz;

	sz = FIELD_PREP(DISP_POSTMASK_SIZE_HSIZE, timing->hactive.typ) |
	     FIELD_PREP(DISP_POSTMASK_SIZE_VSIZE, timing->vactive.typ);

	mtk_disp_comp_write(dev, DISP_POSTMASK_SIZE, sz);
	mtk_disp_comp_write(dev, DISP_POSTMASK_CFG, POSTMASK_RELAY_MODE);
}

void mtk_postmask_start(struct udevice *dev)
{
	mtk_disp_comp_write(dev, DISP_POSTMASK_EN, POSTMASK_EN);
}

static const struct udevice_id mtk_disp_postmask_ids[] = {
	{ .compatible = "mediatek,mt6789-disp-postmask" },
	{ .compatible = "mediatek,mt8192-disp-postmask" },
	{ }
};

U_BOOT_DRIVER(mtk_disp_postmask) = {
	.name		= "mtk_disp_postmask",
	.id		= UCLASS_MISC,
	.of_match	= mtk_disp_postmask_ids,
	.probe		= mtk_disp_comp_probe,
	.priv_auto	= sizeof(struct mtk_disp_comp_priv),
};
