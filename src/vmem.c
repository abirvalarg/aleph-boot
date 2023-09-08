#include "vmem.h"
#include "types.h"

#define KERNEL_MEMORY_START ((void*)0x80000000)

void vmem_table1_level1_clear(void)
{
	u32 *table = KERNEL_MEMORY_START;
	for(u32 pos = 0; pos < 16 * 1024 / 4; pos++)
		table[pos] = 0;
}

void vmem_fill_used_bitfield(u32 mem_size)
{
	u8 *start_of_bitfield = KERNEL_MEMORY_START + 16 * 1024;
	u64 divident = 8 * (u64)mem_size - 128 * 1024;
	u32 num_bytes = divident / 9 + (divident % 9 ? 1 : 0);
	for(u32 pos = 0; pos < num_bytes; pos++)
		start_of_bitfield[pos] = 0;
}
