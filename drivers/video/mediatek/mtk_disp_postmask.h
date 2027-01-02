/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _MTK_DISP_POSTMASK_H
#define _MTK_DISP_POSTMASK_H

struct display_timing;
struct udevice;

void mtk_postmask_config(struct udevice *dev,
			 const struct display_timing *timing);
void mtk_postmask_start(struct udevice *dev);

#endif
