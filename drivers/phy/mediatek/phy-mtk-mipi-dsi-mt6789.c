// SPDX-License-Identifier: GPL-2.0-only
/*
 * MediaTek MT6789 MIPI-TX D-PHY support
 */

#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/kernel.h>
#include <linux/math64.h>

#include "phy-mtk-io.h"
#include "phy-mtk-mipi-dsi.h"

#define MIPITX_LANE_CON		0x000c
#define MIPITX_PRESERVED	0x0014
#define MIPITX_PLL_PWR		0x0028
#define MIPITX_PLL_CON0		0x002c
#define MIPITX_PLL_CON1		0x0030
#define MIPITX_PLL_CON4		0x003c
#define MIPITX_SW_CTRL_CON4	0x0060

#define MIPITX_D2_SW_CTL_EN	0x0144
#define MIPITX_D2_SW_LPTX_PRE_OE	0x0148
#define MIPITX_D2C_SW_LPTX_PRE_OE	0x0168
#define MIPITX_D0_SW_CTL_EN	0x0244
#define MIPITX_D0_SW_LPTX_PRE_OE	0x0248
#define MIPITX_D0C_SW_LPTX_PRE_OE	0x0268
#define MIPITX_CK_CKMODE_EN	0x0328
#define DSI_CK_CKMODE_EN	BIT(0)
#define MIPITX_CK_SW_CTL_EN	0x0344
#define MIPITX_CK_SW_LPTX_PRE_OE	0x0348
#define MIPITX_CKC_SW_LPTX_PRE_OE	0x0368
#define MIPITX_D1_SW_CTL_EN	0x0444
#define MIPITX_D1_SW_LPTX_PRE_OE	0x0448
#define MIPITX_D1C_SW_LPTX_PRE_OE	0x0468
#define MIPITX_D3_SW_CTL_EN	0x0544
#define MIPITX_D3_SW_LPTX_PRE_OE	0x0548
#define MIPITX_D3C_SW_LPTX_PRE_OE	0x0568
#define DSI_SW_CTL_EN		BIT(0)
#define AD_DSI_PLL_SDM_PWR_ON	BIT(0)
#define AD_DSI_PLL_SDM_ISO_EN	BIT(1)
#define RG_DSI_PLL_EN		BIT(4)
#define RG_DSI_PLL_POSDIV	GENMASK(10, 8)
#define MIPITX_PLL_CON4_DEFAULT	0x00ff12e0
#define MIPITX_LANE_CON_RESET	0x3fff0180
#define MIPITX_LANE_CON_EN	0x3fff0080
#define MIPITX_LANE_CON_PWR_OFF	0x3fff0100
#define MIPITX_SW_CTRL_CON4_EN	BIT(0)

static u64 mtk_mipi_tx_pll_determine_rate_mt6789(struct mtk_mipi_tx *mipi_tx,
						 u64 rate)
{
	return clamp_val(rate, 125000000, 1600000000);
}

static int mtk_mipi_tx_pll_enable_mt6789(struct mtk_mipi_tx *mipi_tx)
{
	void __iomem *base = mipi_tx->regs;
	unsigned int txdiv, txdiv0;
	u64 pcw;

	if (mipi_tx->data_rate >= 2000000000) {
		txdiv = 1;
		txdiv0 = 0;
	} else if (mipi_tx->data_rate >= 1000000000) {
		txdiv = 2;
		txdiv0 = 1;
	} else if (mipi_tx->data_rate >= 500000000) {
		txdiv = 4;
		txdiv0 = 2;
	} else if (mipi_tx->data_rate > 250000000) {
		txdiv = 8;
		txdiv0 = 3;
	} else if (mipi_tx->data_rate >= 125000000) {
		txdiv = 16;
		txdiv0 = 4;
	} else {
		return -EINVAL;
	}

	pcw = div_u64(((u64)mipi_tx->data_rate * txdiv) << 24, 26000000);

	writel(0, base + MIPITX_PRESERVED);
	writel(MIPITX_PLL_CON4_DEFAULT, base + MIPITX_PLL_CON4);
	writel(MIPITX_LANE_CON_RESET, base + MIPITX_LANE_CON);
	udelay(600);
	writel(MIPITX_LANE_CON_EN, base + MIPITX_LANE_CON);

	mtk_phy_set_bits(base + MIPITX_D0_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_set_bits(base + MIPITX_D1_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_set_bits(base + MIPITX_D2_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_set_bits(base + MIPITX_D3_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_set_bits(base + MIPITX_CK_SW_CTL_EN, DSI_SW_CTL_EN);

	mtk_phy_set_bits(base + MIPITX_PLL_PWR, AD_DSI_PLL_SDM_PWR_ON);
	udelay(100);
	mtk_phy_clear_bits(base + MIPITX_PLL_PWR, AD_DSI_PLL_SDM_ISO_EN);

	writel((u32)pcw, base + MIPITX_PLL_CON0);
	mtk_phy_update_field(base + MIPITX_PLL_CON1, RG_DSI_PLL_POSDIV, txdiv0);
	mtk_phy_set_bits(base + MIPITX_PLL_CON1, RG_DSI_PLL_EN);
	udelay(100);

	mtk_phy_set_bits(base + MIPITX_SW_CTRL_CON4, MIPITX_SW_CTRL_CON4_EN);

	return 0;
}

static void mtk_mipi_tx_pll_disable_mt6789(struct mtk_mipi_tx *mipi_tx)
{
	void __iomem *base = mipi_tx->regs;

	mtk_phy_clear_bits(base + MIPITX_PLL_CON1, RG_DSI_PLL_EN);
	mtk_phy_clear_bits(base + MIPITX_SW_CTRL_CON4, MIPITX_SW_CTRL_CON4_EN);

	mtk_phy_set_bits(base + MIPITX_PLL_PWR, AD_DSI_PLL_SDM_ISO_EN);
	mtk_phy_clear_bits(base + MIPITX_PLL_PWR, AD_DSI_PLL_SDM_PWR_ON);

	writel(MIPITX_LANE_CON_RESET, base + MIPITX_LANE_CON);
	writel(MIPITX_LANE_CON_PWR_OFF, base + MIPITX_LANE_CON);
}

static void mtk_mipi_tx_power_on_signal_mt6789(struct mtk_mipi_tx *mipi_tx)
{
	void __iomem *base = mipi_tx->regs;

	mtk_phy_set_bits(base + MIPITX_D2_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_set_bits(base + MIPITX_D2C_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_set_bits(base + MIPITX_D0_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_set_bits(base + MIPITX_D0C_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_set_bits(base + MIPITX_CK_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_set_bits(base + MIPITX_CKC_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_set_bits(base + MIPITX_D1_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_set_bits(base + MIPITX_D1C_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_set_bits(base + MIPITX_D3_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_set_bits(base + MIPITX_D3C_SW_LPTX_PRE_OE, BIT(0));

	mtk_phy_clear_bits(base + MIPITX_D0_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_clear_bits(base + MIPITX_D1_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_clear_bits(base + MIPITX_D2_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_clear_bits(base + MIPITX_D3_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_clear_bits(base + MIPITX_CK_SW_CTL_EN, DSI_SW_CTL_EN);

	mtk_phy_set_bits(base + MIPITX_CK_CKMODE_EN, DSI_CK_CKMODE_EN);
}

static void mtk_mipi_tx_power_off_signal_mt6789(struct mtk_mipi_tx *mipi_tx)
{
	void __iomem *base = mipi_tx->regs;

	mtk_phy_clear_bits(base + MIPITX_D2_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_clear_bits(base + MIPITX_D2C_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_clear_bits(base + MIPITX_D0_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_clear_bits(base + MIPITX_D0C_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_clear_bits(base + MIPITX_CK_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_clear_bits(base + MIPITX_CKC_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_clear_bits(base + MIPITX_D1_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_clear_bits(base + MIPITX_D1C_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_clear_bits(base + MIPITX_D3_SW_LPTX_PRE_OE, BIT(0));
	mtk_phy_clear_bits(base + MIPITX_D3C_SW_LPTX_PRE_OE, BIT(0));

	mtk_phy_set_bits(base + MIPITX_D0_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_set_bits(base + MIPITX_D1_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_set_bits(base + MIPITX_D2_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_set_bits(base + MIPITX_D3_SW_CTL_EN, DSI_SW_CTL_EN);
	mtk_phy_set_bits(base + MIPITX_CK_SW_CTL_EN, DSI_SW_CTL_EN);
}

const struct mtk_mipitx_data mt6789_mipitx_data = {
	.pll_determine_rate = mtk_mipi_tx_pll_determine_rate_mt6789,
	.pll_enable = mtk_mipi_tx_pll_enable_mt6789,
	.pll_disable = mtk_mipi_tx_pll_disable_mt6789,
	.mipi_tx_enable_signal = mtk_mipi_tx_power_on_signal_mt6789,
	.mipi_tx_disable_signal = mtk_mipi_tx_power_off_signal_mt6789,
};
