// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek SMI local arbiter (larb) and smi_common driver
 *
 * Copyright (c) 2026 BayLibre, SAS.
 * Author: Julien Stephan <jstephan@baylibre.com>
 */

#include <asm/io.h>
#include <clk.h>
#include <dm.h>
#include <dm/device_compat.h>
#include <errno.h>
#include <linux/arm-smccc.h>
#include <linux/bitops.h>
#include <mtk_smi.h>

#define SMI_L1LEN			0x100
#define SMI_BUS_SEL			0x220
#define SMI_PREULTRA_MASK1		0x244
#define SMI_DCM				0x300
#define SMI_DUMMY			0x444

#define SMI_LARB_SLP_CON		0x00c
#define SMI_LARB_CMD_THRT_CON		0x024
#define SMI_LARB_SW_FLAG		0x040
#define SMI_LARB_OSTDL_PORT		0x200

#define SMI_LARB_NONSEC_CON(port)	(0x380 + 4 * (port))
#define MMU_EN					BIT(0)

#define SMI_LARB_PORT_NR_MAX		32

/*
 * On the newer larbs the mmu_en bits above live in the secure world, where
 * "the mmu_en bits of LARB_NONSEC_CON have no effect", as the Linux driver
 * puts it. Which ports of a larb go through the IOMMU is told to the secure
 * monitor instead; U-Boot sets up no page table, so it asks for none.
 */
#define MTK_SIP_SMC_CONVENTION		(IS_ENABLED(CONFIG_ARM64) ? \
					 ARM_SMCCC_SMC_64 : ARM_SMCCC_SMC_32)

#define MTK_SIP_KERNEL_IOMMU_CONTROL	ARM_SMCCC_CALL_VAL(ARM_SMCCC_FAST_CALL, \
							   MTK_SIP_SMC_CONVENTION, \
							   ARM_SMCCC_OWNER_SIP, 0x514)
#define IOMMU_ATF_CMD_CONFIG_SMI_LARB	0

/*
 * The SMI local arbiters gate a multimedia subsystem's access to DRAM. Linux
 * handles them as part of its SMI/IOMMU framework (its mtk-smi driver);
 * U-Boot has no such framework, so this minimal driver only ungates the
 * clocks of a larb and of the smi_common block behind it, on behalf of the
 * DMA master sitting in front of it.
 */

/**
 * struct mtk_smi_common_priv - private data of an smi_common block
 * @clk_bulk: clocks of the smi_common block
 * @enable_count: number of larbs that enabled the smi_common block
 */
struct mtk_smi_reg_pair {
	u32 offset;
	u32 value;
};

struct mtk_smi_common_data {
	bool sub_common;
	bool init_sub_commons;
	u32 bus_sel;
	const struct mtk_smi_reg_pair *init;
	unsigned int init_nr;
};

struct mtk_smi_common_priv {
	struct clk_bulk clk_bulk;
	void __iomem *sub_base[2];
	unsigned int sub_count;
	void __iomem *base;
	const struct mtk_smi_common_data *data;
	unsigned int enable_count;
};

/**
 * struct mtk_smi_larb_data - per-SoC larb data
 * @port_sec_ctl: the port mmu_en bits are controlled by the secure world
 */
struct mtk_smi_larb_data {
	bool port_sec_ctl;
	const u8 (*ostd)[SMI_LARB_PORT_NR_MAX];
	const u8 *ostd_nr;
	u32 cmd_thrt;
};

/**
 * struct mtk_smi_larb_priv - private data of an SMI larb
 * @clk_bulk: clocks of the larb
 * @smi_common: smi_common device behind the larb, if handled by this driver
 * @base: larb register window
 * @data: per-SoC larb data, NULL when there is none
 * @enable_count: number of DMA masters that enabled the larb
 */
struct mtk_smi_larb_priv {
	struct clk_bulk clk_bulk;
	struct udevice *smi_common;
	void __iomem *base;
	const struct mtk_smi_larb_data *data;
	unsigned int larb_id;
	unsigned int enable_count;
};

static const u8 mt6789_ostd_nr[21] = {
	4, 5, 5, 0, 14, 0, 0, 13, 0, 30, 0, 0, 0, 12, 6, 0, 17, 17, 0, 4, 6,
};

static const u8 mt6789_ostd[][SMI_LARB_PORT_NR_MAX] = {
	[0] = {0x2, 0x2, 0x28, 0x6},
	[1] = {0x2, 0x18, 0x6, 0x6, 0x6},
	[2] = {0x6, 0x6, 0x6, 0x6, 0x1},
	[4] = {0x28, 0x1, 0xc, 0x1, 0x1, 0x1, 0x1, 0x1, 0x1, 0x2, 0x18, 0x1,
		0x2, 0x2},
	[7] = {0x1, 0x3, 0x1, 0x1, 0x1, 0x3, 0x2, 0xd, 0x7, 0x5, 0x3, 0x1, 0x5},
	[9] = {0xa, 0x7, 0xf, 0x8, 0x1, 0x8, 0x9, 0x3, 0x3, 0x6, 0x7, 0x4,
		0xa, 0x3, 0x4, 0xe, 0x1, 0x7, 0x8, 0x7, 0x7, 0x1, 0x6, 0x2,
		0xf, 0x8, 0x1, 0x1, 0x1},
	[13] = {0x2, 0xc, 0xc, 0x1, 0x1, 0x1, 0x6, 0x6, 0x6, 0x12, 0x6, 0x1},
	[14] = {0x1, 0x1, 0x1, 0x1, 0x12, 0x6},
	[16] = {0x28, 0x14, 0x2, 0xc, 0x18, 0x4, 0x28, 0x14, 0x4, 0x4, 0x4, 0x2,
		0x4, 0x2, 0x8, 0x4, 0x4},
	[17] = {0x28, 0x14, 0x2, 0xc, 0x18, 0x4, 0x28, 0x14, 0x4, 0x4, 0x4, 0x2,
		0x4, 0x2, 0x8, 0x4, 0x4},
	[19] = {0x2, 0x2, 0x4, 0x2},
	[20] = {0x9, 0x9, 0x5, 0x5, 0x1, 0x1},
};

static const struct mtk_smi_larb_data mt6789_larb_data = {
	.ostd = mt6789_ostd,
	.ostd_nr = mt6789_ostd_nr,
	.cmd_thrt = 0x370256,
};

static const struct mtk_smi_reg_pair mt6789_sub_common_init[] = {
	{ SMI_L1LEN, 0xa },
	{ SMI_PREULTRA_MASK1, 0x2105 },
	{ SMI_DCM, 0x4f1 },
	{ SMI_DUMMY, 0x1 },
};

static const struct mtk_smi_common_data mt6789_sub_common_data = {
	.sub_common = true,
	.init = mt6789_sub_common_init,
	.init_nr = ARRAY_SIZE(mt6789_sub_common_init),
};

static const struct mtk_smi_common_data mt6789_common_data = {
	.init_sub_commons = true,
	.bus_sel = BIT(2) | BIT(4) | BIT(8) | BIT(10) | BIT(14),
	.init = mt6789_sub_common_init,
	.init_nr = ARRAY_SIZE(mt6789_sub_common_init),
};

/* the MT8189 and MT8366 larbs are the MT8188 IP */
static const struct mtk_smi_larb_data mt8188_larb_data = {
	.port_sec_ctl = true,
};

static int mtk_smi_larb_bypass_iommu(struct udevice *dev)
{
	struct arm_smccc_res res;
	u32 larb_id;
	int ret;

	ret = dev_read_u32(dev, "mediatek,larb-id", &larb_id);
	if (ret) {
		dev_err(dev, "cannot read mediatek,larb-id: %d\n", ret);
		return ret;
	}

	/* the fourth argument is the mask of the ports using the IOMMU */
	arm_smccc_smc(MTK_SIP_KERNEL_IOMMU_CONTROL, IOMMU_ATF_CMD_CONFIG_SMI_LARB,
		      larb_id, 0, 0, 0, 0, 0, &res);
	if (res.a0) {
		dev_err(dev, "cannot take larb %u out of the iommu: %ld\n",
			larb_id, res.a0);
		return -EIO;
	}

	return 0;
}

static int mtk_smi_common_enable(struct udevice *dev)
{
	struct mtk_smi_common_priv *priv = dev_get_priv(dev);
	int ret;

	/* several larbs sit behind one smi_common, only the first ungates it */
	if (priv->enable_count++)
		return 0;

	ret = clk_enable_bulk(&priv->clk_bulk);
	if (ret) {
		dev_err(dev, "failed to enable clocks: %d\n", ret);
		priv->enable_count = 0;
		return ret;
	}

	if (priv->data && priv->data->init_sub_commons) {
		unsigned int i, j;

		for (i = 0; i < priv->sub_count; i++) {
			for (j = 0; j < priv->data->init_nr; j++)
				writel(priv->data->init[j].value,
				       priv->sub_base[i] +
				       priv->data->init[j].offset);
		}
	}

	if (priv->data && priv->data->bus_sel)
		writel(priv->data->bus_sel, priv->base + SMI_BUS_SEL);

	if (priv->data && priv->data->init && !priv->data->init_sub_commons) {
		unsigned int i;

		for (i = 0; i < priv->data->init_nr; i++)
			writel(priv->data->init[i].value,
			       priv->base + priv->data->init[i].offset);
	}

	return 0;
}

static int mtk_smi_common_disable(struct udevice *dev)
{
	struct mtk_smi_common_priv *priv = dev_get_priv(dev);
	int ret;

	if (!priv->enable_count || --priv->enable_count)
		return 0;

	ret = clk_disable_bulk(&priv->clk_bulk);
	if (ret)
		dev_err(dev, "failed to disable clocks: %d\n", ret);

	return ret;
}

static int mtk_smi_common_probe(struct udevice *dev)
{
	struct mtk_smi_common_priv *priv = dev_get_priv(dev);
	int ret, i;

	priv->base = dev_remap_addr(dev);
	if (!priv->base)
		return -EINVAL;

	priv->data = (const struct mtk_smi_common_data *)dev_get_driver_data(dev);

	ret = clk_get_bulk(dev, &priv->clk_bulk);
	if (ret)
		dev_err(dev, "failed to get clocks: %d\n", ret);

	if (priv->data && priv->data->init_sub_commons) {
		for (i = 0; i < ARRAY_SIZE(priv->sub_base); i++) {
			ofnode node = ofnode_parse_phandle(dev_ofnode(dev),
							   "mediatek,smi", i);
			fdt_addr_t addr;

			if (!ofnode_valid(node))
				break;
			addr = ofnode_get_addr(node);
			if (addr == FDT_ADDR_T_NONE)
				return -EINVAL;
			priv->sub_base[i] = map_physmem(addr, 0x1000, MAP_NOCACHE);
			priv->sub_count++;
		}
	}

	return ret;
}

static const struct udevice_id mtk_smi_common_ids[] = {
	{
		.compatible = "mediatek,mt6789-smi-common",
		.data = (ulong)&mt6789_common_data,
	},
	{
		.compatible = "mediatek,mt6789-smi-sub-common",
		.data = (ulong)&mt6789_sub_common_data,
	},
	{ .compatible = "mediatek,mt8189-smi-common" },
	{ .compatible = "mediatek,mt8365-smi-common" },
	{ .compatible = "mediatek,mt8366-smi-common" },
	{ }
};

U_BOOT_DRIVER(mtk_smi_common) = {
	.name	   = "mtk_smi_common",
	.id	   = UCLASS_MEMORY,
	.of_match  = mtk_smi_common_ids,
	.probe	   = mtk_smi_common_probe,
	.priv_auto = sizeof(struct mtk_smi_common_priv),
};

int mtk_smi_larb_enable(struct udevice *dev)
{
	struct mtk_smi_larb_priv *priv = dev_get_priv(dev);
	int ret;

	/* one larb feeds several DMA masters, only the first ungates it */
	if (priv->enable_count++)
		return 0;

	if (priv->smi_common) {
		ret = mtk_smi_common_enable(priv->smi_common);
		if (ret)
			goto err;
	}

	ret = clk_enable_bulk(&priv->clk_bulk);
	if (ret) {
		dev_err(dev, "failed to enable clocks: %d\n", ret);
		goto err_disable_common;
	}

	/* as in Linux, only talk to the secure monitor once the larb is on */
	if (priv->data && priv->data->port_sec_ctl) {
		ret = mtk_smi_larb_bypass_iommu(dev);
		if (ret)
			goto err_disable_clks;
	}

	if (priv->data && priv->data->ostd) {
		unsigned int i;

		writel(0, priv->base + SMI_LARB_SLP_CON);
		if (priv->data->cmd_thrt)
			writel(priv->data->cmd_thrt,
			       priv->base + SMI_LARB_CMD_THRT_CON);
		writel(1, priv->base + SMI_LARB_SW_FLAG);
		if (priv->larb_id < ARRAY_SIZE(mt6789_ostd_nr)) {
			for (i = 0; i < priv->data->ostd_nr[priv->larb_id]; i++)
				writel(priv->data->ostd[priv->larb_id][i],
				       priv->base + SMI_LARB_OSTDL_PORT + 4 * i);
		}
	}

	return 0;

err_disable_clks:
	clk_disable_bulk(&priv->clk_bulk);
err_disable_common:
	if (priv->smi_common)
		mtk_smi_common_disable(priv->smi_common);
err:
	priv->enable_count = 0;

	return ret;
}

int mtk_smi_larb_disable(struct udevice *dev)
{
	struct mtk_smi_larb_priv *priv = dev_get_priv(dev);
	int ret;

	if (!priv->enable_count)
		return -EINVAL;

	if (--priv->enable_count)
		return 0;

	ret = clk_disable_bulk(&priv->clk_bulk);
	if (ret)
		dev_err(dev, "failed to disable clocks: %d\n", ret);

	if (priv->smi_common)
		mtk_smi_common_disable(priv->smi_common);

	return ret;
}

void mtk_smi_larb_port_set_pa(struct udevice *dev, u32 port_mask)
{
	struct mtk_smi_larb_priv *priv = dev_get_priv(dev);
	unsigned int port;

	for (port = 0; port < SMI_LARB_PORT_NR_MAX; port++) {
		if (port_mask & BIT(port))
			clrbits_le32(priv->base + SMI_LARB_NONSEC_CON(port),
				     MMU_EN);
	}
}

static int mtk_smi_larb_probe(struct udevice *dev)
{
	struct mtk_smi_larb_priv *priv = dev_get_priv(dev);
	int ret;

	priv->base = dev_remap_addr(dev);
	if (!priv->base)
		return -EINVAL;

	ret = clk_get_bulk(dev, &priv->clk_bulk);
	if (ret) {
		dev_err(dev, "failed to get clocks: %d\n", ret);
		return ret;
	}

	/*
	 * Not every smi_common block is handled by this driver: where it
	 * isn't, its clocks are already ungated by the time the DMA masters
	 * run, so having no device for it is not an error.
	 */
	ret = uclass_get_device_by_phandle(UCLASS_MEMORY, dev, "mediatek,smi",
					   &priv->smi_common);
	if (ret == -ENODEV || ret == -ENOENT) {
		dev_dbg(dev, "no smi_common device: %d\n", ret);
		priv->smi_common = NULL;
	} else if (ret) {
		dev_err(dev, "failed to get smi_common device: %d\n", ret);
		return ret;
	}

	priv->data = (const struct mtk_smi_larb_data *)dev_get_driver_data(dev);

	ret = dev_read_u32(dev, "mediatek,larb-id", &priv->larb_id);
	if (ret)
		priv->larb_id = 0;

	return 0;
}

/*
 * The MT8365 larbs also carry the generic mediatek,mt8186-smi-larb
 * compatible, which is the one matched here. The MT8366 ones only have
 * their own, as that SoC is not upstream yet.
 */
static const struct udevice_id mtk_smi_larb_ids[] = {
	{
		.compatible = "mediatek,mt8186-smi-larb",
	},
	{
		.compatible = "mediatek,mt6789-smi-larb",
		.data = (ulong)&mt6789_larb_data,
	},
	{
		.compatible = "mediatek,mt8188-smi-larb",
		.data = (ulong)&mt8188_larb_data,
	},
	{
		.compatible = "mediatek,mt8189-smi-larb",
		.data = (ulong)&mt8188_larb_data,
	},
	{
		.compatible = "mediatek,mt8366-smi-larb",
		.data = (ulong)&mt8188_larb_data,
	},
	{ }
};

U_BOOT_DRIVER(mtk_smi_larb) = {
	.name	   = "mtk_smi_larb",
	.id	   = UCLASS_MEMORY,
	.of_match  = mtk_smi_larb_ids,
	.probe	   = mtk_smi_larb_probe,
	.priv_auto = sizeof(struct mtk_smi_larb_priv),
};
