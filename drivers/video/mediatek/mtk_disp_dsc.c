// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek Video Display Stream Compression support
 */

#include <dm/device.h>
#include <fdtdec.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/kernel.h>
#include <mipi_dsi.h>

#include "mtk_disp_comp.h"
#include "mtk_disp_dsc.h"

#define DISP_REG_DSC_CON	0x0000
#define DSC_EN			BIT(0)
#define DSC_UFOE_SEL		BIT(16)
#define DSC_CON_EN		BIT(7)
#define DSC_CON_EN_1_2		(BIT(7) | BIT(14))

#define DISP_REG_DSC_SPR	0x0014
#define DISP_REG_DSC_PIC_W	0x0018
#define DISP_REG_DSC_PIC_H	0x001c
#define DISP_REG_DSC_SLICE_W	0x0020
#define DISP_REG_DSC_SLICE_H	0x0024
#define DISP_REG_DSC_CHUNK_SIZE	0x0028
#define DISP_REG_DSC_BUF_SIZE	0x002c
#define DISP_REG_DSC_MODE	0x0030
#define DSC_SLICE_MODE		BIT(0)
#define DSC_INIT_DELAY_HEIGHT_1	BIT(8)
#define DISP_REG_DSC_CFG	0x0034
#define DSC_CFG_8BPC		0x22
#define DISP_REG_DSC_PAD	0x0038
#define DISP_REG_DSC_ENC_WIDTH	0x003c
#define DISP_REG_DSC_DBG_CON	0x0060
#define DSC_CKSM_CAL_EN		BIT(9)
#define DISP_REG_DSC_PPS(n)	(0x0080 + 0x4 * (n))
#define DISP_REG_DSC_SHADOW	0x0200
#define DSC_SHADOW_MASK		GENMASK(6, 5)
#define DSC_SHADOW_1_1		0x20
#define DSC_SHADOW_1_2		0x40

static u32 mtk_dsc_rc_range_pair(const struct mipi_dsi_dsc_range_params *lo,
				 const struct mipi_dsi_dsc_range_params *hi)
{
	return ((hi->range_bpg_offset & 0x3f) << 26) |
	       ((hi->range_max_qp & 0x1f) << 21) |
	       ((hi->range_min_qp & 0x1f) << 16) |
	       ((lo->range_bpg_offset & 0x3f) << 10) |
	       ((lo->range_max_qp & 0x1f) << 5) |
	       (lo->range_min_qp & 0x1f);
}

static u32 mtk_dsc_rc_range_last(const struct mipi_dsi_dsc_range_params *p)
{
	return ((p->range_bpg_offset & 0x3f) << 10) |
	       ((p->range_max_qp & 0x1f) << 5) |
	       (p->range_min_qp & 0x1f);
}

void mtk_dsc_config(struct udevice *dev, const struct display_timing *timing,
		    const struct mipi_dsi_dsc_config *dsc)
{
	unsigned int slice_count, slice_width, slice_height;
	unsigned int pic_width, pic_group_width, slice_group_width;
	unsigned int pic_height_ext_num, chunk_size, pad_num;
	unsigned int h = timing->vactive.typ;
	u32 dsc_con, reg_val;
	int i;

	if (!dsc) {
		mtk_disp_comp_update(dev, DISP_REG_DSC_CON,
				     BIT(4) | BIT(2) | DSC_UFOE_SEL,
				     BIT(4) | BIT(2) | DSC_UFOE_SEL);
		return;
	}

	slice_count = dsc->slice_count ? dsc->slice_count : 1;
	slice_width = dsc->slice_width;
	slice_height = dsc->slice_height;
	pic_width = slice_width * slice_count;
	pic_group_width = (pic_width + 2) / 3;
	slice_group_width = (slice_width + 2) / 3;
	pic_height_ext_num = DIV_ROUND_UP(h, slice_height);
	chunk_size = dsc->slice_chunk_size;
	pad_num = DIV_ROUND_UP(chunk_size * slice_count, 3) * 3 -
		  chunk_size * slice_count;

	mtk_disp_comp_write(dev, DISP_REG_DSC_SPR, 0);
	mtk_disp_comp_write(dev, DISP_REG_DSC_ENC_WIDTH,
			    pic_width << 16 | slice_width);

	dsc_con = dsc->dsc_version_minor == 2 ? DSC_CON_EN_1_2 : DSC_CON_EN;
	dsc_con |= DSC_UFOE_SEL;
	mtk_disp_comp_write(dev, DISP_REG_DSC_CON, dsc_con);

	mtk_disp_comp_write(dev, DISP_REG_DSC_PIC_W,
			    (pic_group_width - 1) << 16 | pic_width);
	mtk_disp_comp_write(dev, DISP_REG_DSC_PIC_H,
			    (pic_height_ext_num * slice_height - 1) << 16 |
			    (h - 1));
	mtk_disp_comp_write(dev, DISP_REG_DSC_SLICE_W,
			    (slice_group_width - 1) << 16 | slice_width);
	mtk_disp_comp_write(dev, DISP_REG_DSC_SLICE_H,
			    (slice_width % 3) << 30 |
			    (pic_height_ext_num - 1) << 16 |
			    (slice_height - 1));
	mtk_disp_comp_write(dev, DISP_REG_DSC_CHUNK_SIZE, chunk_size);
	mtk_disp_comp_write(dev, DISP_REG_DSC_PAD, pad_num);
	mtk_disp_comp_write(dev, DISP_REG_DSC_BUF_SIZE, chunk_size * slice_height);

	reg_val = (slice_count > 1 ? DSC_SLICE_MODE : 0) |
		  DSC_INIT_DELAY_HEIGHT_1;
	mtk_disp_comp_update(dev, DISP_REG_DSC_MODE, reg_val, 0xffff);
	mtk_disp_comp_write(dev, DISP_REG_DSC_CFG, DSC_CFG_8BPC);
	mtk_disp_comp_update(dev, DISP_REG_DSC_DBG_CON, DSC_CKSM_CAL_EN,
			     DSC_CKSM_CAL_EN);
	mtk_disp_comp_update(dev, DISP_REG_DSC_SHADOW,
			     dsc->dsc_version_minor == 2 ?
			     DSC_SHADOW_1_2 : DSC_SHADOW_1_1,
			     DSC_SHADOW_MASK);

	reg_val = dsc->line_buf_depth |
		  dsc->bits_per_component << 4 |
		  dsc->bits_per_pixel << 8 |
		  (dsc->convert_rgb ? BIT(18) : 0) |
		  (dsc->block_pred_enable ? BIT(19) : 0);
	mtk_disp_comp_write(dev, DISP_REG_DSC_PPS(0), reg_val);

	reg_val = dsc->initial_xmit_delay | dsc->initial_dec_delay << 16;
	mtk_disp_comp_write(dev, DISP_REG_DSC_PPS(1), reg_val);

	reg_val = dsc->initial_scale_value |
		  dsc->scale_increment_interval << 16;
	mtk_disp_comp_write(dev, DISP_REG_DSC_PPS(2), reg_val);

	reg_val = dsc->scale_decrement_interval |
		  dsc->first_line_bpg_offset << 16;
	mtk_disp_comp_write(dev, DISP_REG_DSC_PPS(3), reg_val);

	reg_val = dsc->nfl_bpg_offset | dsc->slice_bpg_offset << 16;
	mtk_disp_comp_write(dev, DISP_REG_DSC_PPS(4), reg_val);

	reg_val = dsc->initial_offset | dsc->final_offset << 16;
	mtk_disp_comp_write(dev, DISP_REG_DSC_PPS(5), reg_val);

	reg_val = dsc->flatness_min_qp | dsc->flatness_max_qp << 8 |
		  dsc->rc_model_size << 16;
	mtk_disp_comp_write(dev, DISP_REG_DSC_PPS(6), reg_val);

	reg_val = dsc->rc_edge_factor | dsc->rc_quant_incr_limit0 << 8 |
		  dsc->rc_quant_incr_limit1 << 16 |
		  dsc->rc_tgt_offset_high << 24 |
		  dsc->rc_tgt_offset_low << 28;
	mtk_disp_comp_write(dev, DISP_REG_DSC_PPS(7), reg_val);

	for (i = 0; i < 3; i++) {
		reg_val = dsc->rc_buf_thresh[i * 4 + 3] << 24 |
			  dsc->rc_buf_thresh[i * 4 + 2] << 16 |
			  dsc->rc_buf_thresh[i * 4 + 1] << 8 |
			  dsc->rc_buf_thresh[i * 4];
		mtk_disp_comp_write(dev, DISP_REG_DSC_PPS(8 + i), reg_val);
	}
	reg_val = dsc->rc_buf_thresh[13] << 8 | dsc->rc_buf_thresh[12];
	mtk_disp_comp_write(dev, DISP_REG_DSC_PPS(11), reg_val);

	for (i = 0; i < 7; i++) {
		reg_val = mtk_dsc_rc_range_pair(&dsc->rc_range_params[i * 2],
						&dsc->rc_range_params[i * 2 + 1]);
		mtk_disp_comp_write(dev, DISP_REG_DSC_PPS(12 + i), reg_val);
	}
	mtk_disp_comp_write(dev, DISP_REG_DSC_PPS(19),
			    mtk_dsc_rc_range_last(&dsc->rc_range_params[14]));
}

void mtk_dsc_start(struct udevice *dev)
{
	mtk_disp_comp_update(dev, DISP_REG_DSC_CON, DSC_EN, DSC_EN);
}

static const struct udevice_id mtk_disp_dsc_ids[] = {
	{ .compatible = "mediatek,mt6789-disp-dsc" },
	{ .compatible = "mediatek,mt8195-disp-dsc" },
	{ }
};

U_BOOT_DRIVER(mtk_disp_dsc) = {
	.name		= "mtk_disp_dsc",
	.id		= UCLASS_MISC,
	.of_match	= mtk_disp_dsc_ids,
	.probe		= mtk_disp_comp_probe,
	.priv_auto	= sizeof(struct mtk_disp_comp_priv),
};
