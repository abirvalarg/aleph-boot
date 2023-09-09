#include "vmem.h"
#include "types.h"

#include "uart.h"

#define KERNEL_MEMORY_START ((void*)0x80000000)
#define NUM_TEMORARY_PAGE_TABLES 8

_Static_assert(NUM_TEMORARY_PAGE_TABLES <= 8, "Too many temporary page tables");

static u32 reserved_size;
static u32 kib_search_starting_point;
__attribute__((aligned(8192)))
static volatile u32 temporary_table1[2048];
__attribute__((aligned(1024)))
static u32 temporary_level2_tables[NUM_TEMORARY_PAGE_TABLES][256];
static u8 temporary_level2_tables_used;

static void dump_temporary_table_level2(u32 *table);

void vmem_table1_level1_clear(void)
{
	u32 *table = KERNEL_MEMORY_START;
	for(u32 pos = 0; pos < 16 * 1024 / 4; pos++)
		table[pos] = 0;
}

void vmem_fill_used_bitfield(u32 mem_size)
{
	u32 *start_of_bitfield = KERNEL_MEMORY_START + 16 * 1024;
	u32 divident = mem_size - 16;
	u32 num_kibs = divident / 8193 + (divident % 8193 ? 1 : 0);
	for(u32 pos = 0; pos < num_kibs * 1024 / 4; pos++)
		start_of_bitfield[pos] = 0;
	reserved_size = (16 + num_kibs) * 1024;
	kib_search_starting_point = 0;
}

void vmem_map_ram(u32 phys_ram_start, u32 mem_size)
{
	u32 num_supersections = mem_size / 16 + (mem_size % 16 ? 1 : 0);
	for(u32 supersection = 0; supersection < num_supersections; supersection++)
	{
		u32 offset = supersection * 16 * 1024 * 1024;
		vmem_map_kernel_supersection(phys_ram_start + offset, (u32)KERNEL_MEMORY_START + offset);
	}
}

void vmem_map_kernel_supersection(u32 phys_addr, u32 virt_addr)
{
	u32 table_offset = (virt_addr - (u32)KERNEL_MEMORY_START) / 1024 / 1024;
	volatile u32 *section_table = KERNEL_MEMORY_START;
	for(unsigned section = 0; section < 16; section++)
	{
		// TEX = 001
		// C = 1
		// B = 1
		// S = 1
		// AP = 001
		section_table[table_offset + section] =
			1	// PXN
			| 1 << 1	// supersection
			| 1 << 2	// B
			| 1 << 3	// C
			| 1 << 4	// XN
			| 0 << 5	// PA[39:36]
			| 0 << 9	// undefined
			| 1 << 10	// AP[1:0]
			| 1 << 12	// TEX
			| 0 << 15	// AP[2]
			| 1 << 16	// S
			| 0 << 17	// nG
			| 1 << 18	// supersection
			| 0 << 19	// NS
			| 0 << 20	// PS[35:32]
			| (phys_addr & (0b11111111 << 24));
	}
}

void vmem_clear_temporary_tables(void)
{
	temporary_level2_tables_used = 0;
	for(unsigned i = 0; i < 2048; i++)
		temporary_table1[i] = 0;
}

VMemStatus vmem_map_temporary_large_page(u32 phys_addr, u32 virt_addr)
{
	u32 level1_index = virt_addr / 1024 / 1024;
	volatile u32 *temp_page_table = 0;
	if((temporary_table1[level1_index] & 0b11) == 0b01)	// is a page table
		temp_page_table = (u32*)(temporary_table1[level1_index] & 0xfffffc00);
	else
	{
		for(u32 temp_table_idx = 0; temp_table_idx < NUM_TEMORARY_PAGE_TABLES; temp_table_idx++)
		{
			if(!(temporary_level2_tables_used & (1 << temp_table_idx)))	// temp table is not used
			{
				temporary_level2_tables_used |= 1 << temp_table_idx;
				temp_page_table = temporary_level2_tables[temp_table_idx];
				break;
			}
		}
		if(!temp_page_table)
			return VMEM_NO_TEMPORARY_TABLES;
		for(u32 i = 0; i < 256; i++)
			temp_page_table[i] = 0;
		temporary_table1[level1_index] =
			0b01	// page table
			| 0 << 2	// PXN
			| 0 << 3	// NS
			| 0 << 4	// SBZ ?
			| 0 << 5	// domain
			| (u32)temp_page_table;
	}
	// bits 19:12
	u32 level2_index = (virt_addr % (1024 * 1024)) >> 12;
	// TEX = 001
	// C = 1
	// B = 1
	// S = 1
	// AP = 001
	for(u32 subpage = 0; subpage < 16; subpage++)
		temp_page_table[level2_index + subpage] =
			0b01	// large page
			| 1 << 2	// B
			| 1 << 3	// C
			| 1 << 4	// AP[1:0]
			| 0b000 << 6	// SBZ ?
			| 0 << 9	// AP[2]
			| 1 << 10	// S
			| 0 << 11	// nG
			| 1 << 12	// TEX
			| 0 << 15	// XN
			| phys_addr;
	return VMEM_OK;
}

VMemStatus vmem_map_temporary_small_page(u32 phys_addr, u32 virt_addr)
{
	u32 level1_index = virt_addr / 1024 / 1024;
	volatile u32 *temp_page_table = 0;
	if((temporary_table1[level1_index] & 0b11) == 0b01)	// is a page table
		temp_page_table = (u32*)(temporary_table1[level1_index] & 0xfffffc00);
	else
	{
		for(u32 temp_table_idx = 0; temp_table_idx < NUM_TEMORARY_PAGE_TABLES; temp_table_idx++)
		{
			if(!(temporary_level2_tables_used & (1 << temp_table_idx)))	// temp table is not used
			{
				temporary_level2_tables_used |= 1 << temp_table_idx;
				temp_page_table = temporary_level2_tables[temp_table_idx];
				break;
			}
		}
		if(!temp_page_table)
			return VMEM_NO_TEMPORARY_TABLES;
		for(u32 i = 0; i < 256; i++)
			temp_page_table[i] = 0;
		temporary_table1[level1_index] =
			0b01	// page table
			| 0 << 2	// PXN
			| 0 << 3	// NS
			| 0 << 4	// SBZ ?
			| 0 << 5	// domain
			| (u32)temp_page_table;
	}
	// bits 19:12
	u32 level2_index = (virt_addr % (1024 * 1024)) >> 12;
	// TEX = 001
	// C = 1
	// B = 1
	// S = 1
	// AP = 001
	temp_page_table[level2_index] =
		0	// XN
		| 1 << 1	// small page
		| 1 << 2	// B
		| 1 << 3	// C
		| 1 << 4	// AP[1:0]
		| 1 << 6	// TEX
		| 0 << 9	// AP[2]
		| 1 << 10	// S
		| 0 << 11	// nG
		| phys_addr;
	return VMEM_OK;
}

VMemStatus vmem_map_temporary_small_page_device(u32 phys_addr, u32 virt_addr)
{
	u32 level1_index = virt_addr / 1024 / 1024;
	volatile u32 *temp_page_table = 0;
	if((temporary_table1[level1_index] & 0b11) == 0b01)	// is a page table
		temp_page_table = (u32*)(temporary_table1[level1_index] & 0xfffffc00);
	else
	{
		for(u32 temp_table_idx = 0; temp_table_idx < NUM_TEMORARY_PAGE_TABLES; temp_table_idx++)
		{
			if(!(temporary_level2_tables_used & (1 << temp_table_idx)))	// temp table is not used
			{
				temporary_level2_tables_used |= 1 << temp_table_idx;
				temp_page_table = temporary_level2_tables[temp_table_idx];
				break;
			}
		}
		if(!temp_page_table)
			return VMEM_NO_TEMPORARY_TABLES;
		for(u32 i = 0; i < 256; i++)
			temp_page_table[i] = 0;
		temporary_table1[level1_index] =
			0b01	// page table
			| 0 << 2	// PXN
			| 0 << 3	// NS
			| 0 << 4	// SBZ ?
			| 0 << 5	// domain
			| (u32)temp_page_table;
	}
	// bits 19:12
	u32 level2_index = (virt_addr % (1024 * 1024)) >> 12;
	// TEX = 000
	// C = 0
	// B = 1
	// S = 0
	// AP = 001
	temp_page_table[level2_index] =
		1	// XN
		| 1 << 1	// small page
		| 1 << 2	// B
		| 0 << 3	// C
		| 1 << 4	// AP[1:0]
		| 0 << 6	// TEX
		| 0 << 9	// AP[2]
		| 0 << 10	// S
		| 0 << 11	// nG
		| phys_addr;
	return VMEM_OK;
}

void vmem_start(void)
{
	// enable client mode for domain 0
	asm("mcr p15, 0, %0, c3, c0, 0"
			:
			: "r" (0b01010101010101010101010101010101)
		);
	u32 ttbr0 =
		1	// C
		| 1 << 1	// S
		| 1 << 3	// RGN (Normal memory, Outer Write-Back Write-Allocate Cacheable.)
		| 0 << 5	// NOS
		| (u32)temporary_table1;
	asm("mcr p15, 0, %0, c2, c0, 0"
			:
			: "r" (ttbr0)
		);
	u32 ttbr1 =
		1	// C
		| 1 << 1	// S
		| 1 << 3	// RGN
		| 0 << 5	// NOS
		| (u32)KERNEL_MEMORY_START;
	asm("mcr p15, 0, %0, c2, c0, 1"
			:
			: "r" (ttbr1)
		);
	asm("mcr p15, 0, %0, c2, c0, 2"
			:
			: "r" (1)
	   );
	u32 syscr;
	asm("mrc p15, 0, %0, c1, c0, 0"
			: "=r" (syscr)
	   );
	syscr &= ~(1 << 1);
	syscr |=
		1 << 12	// instruction cache enable
		| 1 << 11	// branch predictor enable
		| 1 << 2	// cache enable
		| 1;	// MMU enable
	asm("mcr p15, 0, %0, c1, c0, 0"
			:
			: "r" (syscr)
	   );
}

void vmem_dump_temporary_table(void)
{
	for(u32 pos = 0; pos < 2048; pos++)
	{
		if((temporary_table1[pos] & 0b11) == 0b01)
		{
			uart_send_usize(UART0, pos << 20);
			uart_send_str(UART0, ": page table\r\n");
			dump_temporary_table_level2((u32*)(temporary_table1[pos] & 0xfffffc00));
		}
	}
}

static void dump_temporary_table_level2(u32 *table)
{
	for(u32 pos = 0; pos < 256; pos++)
	{
		if((table[pos] & 0b11) == 0b01)
		{
			uart_send_str(UART0, "\tLARGE ");
			uart_send_usize(UART0, pos << 12);
			uart_send_str(UART0, " -> ");
			uart_send_usize(UART0, table[pos] & 0xffff0000);
			uart_send_str(UART0, "\r\n");
			pos += 15;
		}
		else if((table[pos] & 0b10) == 0b10)
		{
			uart_send_str(UART0, "\tSMALL ");
			uart_send_usize(UART0, pos << 12);
			uart_send_str(UART0, " -> ");
			uart_send_usize(UART0, table[pos] & 0xfffff000);
			uart_send_str(UART0, "\r\n");
		}
	}
}
