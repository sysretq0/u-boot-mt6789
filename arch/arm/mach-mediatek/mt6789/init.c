// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2026 sysretq0 <sysretq0@proton.me>
 *
 * MediaTek MT6789 SoC initialization and memory map.
 *
 * Secure EL3, TrustZone TEE, coprocessor (SSPM/SCP/MCUPM) and RKP DRAM
 * windows are left unmapped so speculative accesses from the Cortex-A76
 * cores cannot trigger bus firewall faults.
 */

#include <dm/uclass.h>
#include <fdtdec.h>
#include <stdio.h>
#include <asm/armv8/mmu.h>
#include <asm/global_data.h>
#include <asm/system.h>
#include <linux/kernel.h>
#include <wdt.h>

DECLARE_GLOBAL_DATA_PTR;

static struct mm_region mt6789_mem_map[] = {
	{
		/* SoC MMIO: GIC, topckgen, infracfg, WDT, pwrap, UART, UFS */
		.virt = 0x00000000UL,
		.phys = 0x00000000UL,
		.size = 0x20000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) |
			 PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN,
	}, {
		/* Low DRAM below the secure carveouts */
		.virt = 0x40000000UL,
		.phys = 0x40000000UL,
		.size = 0x08000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) | PTE_BLOCK_OUTER_SHARE,
	}, {
		/* Main DRAM window: U-Boot relocation and kernel staging */
		.virt = 0x51000000UL,
		.phys = 0x51000000UL,
		.size = 0x1e000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) | PTE_BLOCK_OUTER_SHARE,
	}, {
		/* High DRAM rank 0, above 4 GiB */
		.virt = 0x100000000UL,
		.phys = 0x100000000UL,
		.size = 0x03fe00000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) | PTE_BLOCK_OUTER_SHARE,
	}, {
		/* High DRAM rank 1, above 5 GiB */
		.virt = 0x140000000UL,
		.phys = 0x140000000UL,
		.size = 0x0ffe00000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) | PTE_BLOCK_OUTER_SHARE,
	}, {
		/* List terminator */
	}
};

struct mm_region *mem_map = mt6789_mem_map;

int dram_init(void)
{
	return fdtdec_setup_mem_size_base();
}

int dram_init_banksize(void)
{
	/*
	 * Restrict U-Boot's DRAM banks to the same clean windows as the SoC
	 * memory map above. The device tree describes the full 8 GiB DRAM
	 * for the OS, including the secure/coprocessor carveouts that are
	 * deliberately left unmapped here.
	 */
	gd->dram[0].start = 0x60000000;
	gd->dram[0].size = 0x0f000000;
	gd->dram[1].start = 0x100000000;
	gd->dram[1].size = 0x3fe00000;
	gd->dram[2].start = 0x140000000;
	gd->dram[2].size = 0xffe00000;

	return 0;
}

phys_addr_t board_get_usable_ram_top(phys_size_t total_size)
{
	/*
	 * Keep relocation and DMA buffers inside the 32-bit clean DRAM
	 * window (0x60000000..0x6effffff), away from the secure carveouts.
	 */
	return min_t(phys_addr_t, gd->ram_top, 0x6f000000UL);
}

void reset_cpu(void)
{
	struct udevice *wdt;

	if (CONFIG_IS_ENABLED(PSCI_RESET)) {
		psci_system_reset();
	} else {
		uclass_first_device(UCLASS_WDT, &wdt);
		if (wdt)
			wdt_expire_now(wdt, 0);
	}
}

int print_cpuinfo(void)
{
	printf("CPU:   MediaTek MT6789 (Helio G99)\n");
	return 0;
}
