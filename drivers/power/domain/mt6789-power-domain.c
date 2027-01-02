// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek MT6789 power domain support
 */

#include <dm.h>
#include <dt-bindings/power/mt6789-power.h>
#include <linux/bitops.h>

#include "mtk-power-domain.h"

#define MT6789_SPM_PWR_STATUS		0x16c
#define MT6789_SPM_PWR_STATUS_2ND	0x170

#define MT6789_TOP_AXI_PROT_EN_SET	0x2a0
#define MT6789_TOP_AXI_PROT_EN_CLR	0x2a4
#define MT6789_TOP_AXI_PROT_EN_STA1	0x228
#define MT6789_TOP_AXI_PROT_EN_MM_SET	0x2d4
#define MT6789_TOP_AXI_PROT_EN_MM_CLR	0x2d8
#define MT6789_TOP_AXI_PROT_EN_MM_STA1	0x2ec

#define MT6789_TOP_AXI_PROT_EN_1_SET	0x2a8
#define MT6789_TOP_AXI_PROT_EN_1_CLR	0x2ac
#define MT6789_TOP_AXI_PROT_EN_1_STA1	0x258
#define MT6789_TOP_AXI_PROT_EN_2_SET	0x714
#define MT6789_TOP_AXI_PROT_EN_2_CLR	0x718
#define MT6789_TOP_AXI_PROT_EN_2_STA1	0x724

#define MT6789_TOP_AXI_PROT_EN_MM_DISP	(BIT(10) | BIT(12))
#define MT6789_TOP_AXI_PROT_EN_DISP	(BIT(6) | BIT(23))
#define MT6789_TOP_AXI_PROT_EN_1_MFG1	BIT(21)
#define MT6789_TOP_AXI_PROT_EN_2_MFG1	(BIT(5) | BIT(6))
#define MT6789_TOP_AXI_PROT_EN_MFG1	(BIT(21) | BIT(22))
#define MT6789_TOP_AXI_PROT_EN_2_MFG1_2ND	BIT(7)

static const struct mtk_scp_domain_data mt6789_scp_domain[] = {
	[MT6789_POWER_DOMAIN_MD] = {
		.sta_mask = BIT(0),
		.ctl_offs = 0x300,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
	},
	[MT6789_POWER_DOMAIN_CONN] = {
		.sta_mask = BIT(1),
		.ctl_offs = 0x304,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
	},
	[MT6789_POWER_DOMAIN_MFG0] = {
		.sta_mask = BIT(2),
		.ctl_offs = 0x308,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
	},
	[MT6789_POWER_DOMAIN_MFG1] = {
		.sta_mask = BIT(3),
		.ctl_offs = 0x30c,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
		.bp_cfg = {
			BUS_PROT_WR_IGN(INFRA, MT6789_TOP_AXI_PROT_EN_1_MFG1,
					MT6789_TOP_AXI_PROT_EN_1_SET,
					MT6789_TOP_AXI_PROT_EN_1_CLR,
					MT6789_TOP_AXI_PROT_EN_1_STA1),
			BUS_PROT_WR_IGN(INFRA, MT6789_TOP_AXI_PROT_EN_2_MFG1,
					MT6789_TOP_AXI_PROT_EN_2_SET,
					MT6789_TOP_AXI_PROT_EN_2_CLR,
					MT6789_TOP_AXI_PROT_EN_2_STA1),
			BUS_PROT_WR_IGN(INFRA, MT6789_TOP_AXI_PROT_EN_MFG1,
					MT6789_TOP_AXI_PROT_EN_SET,
					MT6789_TOP_AXI_PROT_EN_CLR,
					MT6789_TOP_AXI_PROT_EN_STA1),
			BUS_PROT_WR_IGN(INFRA, MT6789_TOP_AXI_PROT_EN_2_MFG1_2ND,
					MT6789_TOP_AXI_PROT_EN_2_SET,
					MT6789_TOP_AXI_PROT_EN_2_CLR,
					MT6789_TOP_AXI_PROT_EN_2_STA1),
		},
	},
	[MT6789_POWER_DOMAIN_MFG2] = {
		.sta_mask = BIT(4),
		.ctl_offs = 0x310,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
	},
	[MT6789_POWER_DOMAIN_MFG3] = {
		.sta_mask = BIT(5),
		.ctl_offs = 0x314,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
	},
	[MT6789_POWER_DOMAIN_ISP] = {
		.sta_mask = BIT(13),
		.ctl_offs = 0x334,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
	},
	[MT6789_POWER_DOMAIN_IPE] = {
		.sta_mask = BIT(15),
		.ctl_offs = 0x33c,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
	},
	[MT6789_POWER_DOMAIN_VDEC] = {
		.sta_mask = BIT(16),
		.ctl_offs = 0x340,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
	},
	[MT6789_POWER_DOMAIN_VENC] = {
		.sta_mask = BIT(18),
		.ctl_offs = 0x348,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
	},
	[MT6789_POWER_DOMAIN_DISP] = {
		.sta_mask = BIT(21),
		.ctl_offs = 0x354,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
		.bp_cfg = {
			BUS_PROT_WR_IGN(INFRA, MT6789_TOP_AXI_PROT_EN_MM_DISP,
					MT6789_TOP_AXI_PROT_EN_MM_SET,
					MT6789_TOP_AXI_PROT_EN_MM_CLR,
					MT6789_TOP_AXI_PROT_EN_MM_STA1),
			BUS_PROT_WR_IGN(INFRA, MT6789_TOP_AXI_PROT_EN_DISP,
					MT6789_TOP_AXI_PROT_EN_SET,
					MT6789_TOP_AXI_PROT_EN_CLR,
					MT6789_TOP_AXI_PROT_EN_STA1),
		},
	},
	[MT6789_POWER_DOMAIN_AUDIO] = {
		.sta_mask = BIT(22),
		.ctl_offs = 0x358,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
	},
	[MT6789_POWER_DOMAIN_CAM] = {
		.sta_mask = BIT(23),
		.ctl_offs = 0x35c,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
	},
	[MT6789_POWER_DOMAIN_CAM_RAWA] = {
		.sta_mask = BIT(24),
		.ctl_offs = 0x360,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
	},
	[MT6789_POWER_DOMAIN_CAM_RAWB] = {
		.sta_mask = BIT(25),
		.ctl_offs = 0x364,
		.pwr_sta_offs = MT6789_SPM_PWR_STATUS,
		.pwr_sta2nd_offs = MT6789_SPM_PWR_STATUS_2ND,
		.sram_pdn_bits = BIT(8),
		.sram_pdn_ack_bits = BIT(12),
	},
};

MTK_SCP_SOC_DATA(mt6789, mt6789_scp_domain);

static const struct udevice_id mt6789_power_domain_ids[] = {
	{
		.compatible = "mediatek,mt6789-power-controller",
		.data = (ulong)&mt6789_scp_soc_data,
	},
	{ }
};

U_BOOT_DRIVER(mt6789_power_domain) = {
	.name = "mt6789_power_domain",
	.id = UCLASS_POWER_DOMAIN,
	.ops = &mtk_power_domain_ops,
	.probe = mtk_power_controller_probe,
	.of_match = mt6789_power_domain_ids,
	.priv_auto = sizeof(struct mtk_scpsys),
};
