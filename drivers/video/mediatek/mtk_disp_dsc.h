/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _MTK_DISP_DSC_H
#define _MTK_DISP_DSC_H

struct display_timing;
struct mipi_dsi_dsc_config;
struct udevice;

void mtk_dsc_config(struct udevice *dev, const struct display_timing *timing,
		    const struct mipi_dsi_dsc_config *dsc);
void mtk_dsc_start(struct udevice *dev);

#endif
