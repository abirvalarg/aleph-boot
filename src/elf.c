#include "elf.h"
#include "fat.h"
#include "heap.h"
#include "vmem.h"

#include "uart.h"

typedef struct ElfIdent
{
	u8 magic[4];
	u8 class;
	u8 data_encoding;
	u8 version;
	u8 padding[8];
	u8 nident;
} ElfIdent;

typedef struct ElfHeader
{
	ElfIdent ident;
	u16 type;
	u16 machine;
	u32 version;
	u32 entry;
	u32 program_offset;
	u32 section_offset;
	u32 flags;
	u16 ehsize;
	u16 program_header_entry_size;
	u16 program_header_entry_number;
	u16 shentsize;
	u16 shnum;
	u16 shstrndx;
} ElfHeader;

typedef struct ElfHeaderInfo
{
	u32 entry_point;
	u32 program_header_start;
	u16 program_header_entry_size;
	u16 program_header_entry_number;
	ElfLoadStatus status;
} ElfHeaderInfo;

static ElfHeaderInfo decode_header(FatFile *fp, u32 *pos_in_file);

ElfLoadStatus elf_load_kernel(FatFile *fp)
{
	u32 pos_in_file = 0;
	ElfHeaderInfo header_info = decode_header(fp, &pos_in_file);
	if(header_info.status != ELF_LOAD_OK)
		return header_info.status;

	uart_send_str(UART0, "ELF entry point = 0x");
	uart_send_usize(UART0, header_info.entry_point);
	uart_send_str(UART0, "\r\n");

	return ELF_LOAD_OK;
}

static ElfHeaderInfo decode_header(FatFile *fp, u32 *pos_in_file)
{
	ElfHeader header;
	u32 bytes_read = 0;
	do
	{
		FatFileReadResult read_res = FatFile_read(
				fp,
				((u8*)&header) + bytes_read,
				sizeof(ElfHeader) - bytes_read
		);
		if(read_res.status != FAT_OK)
			return (ElfHeaderInfo) { .status = ELF_LOAD_FAT_ERROR };
		if(read_res.length == 0)
			return (ElfHeaderInfo) { .status = ELF_LOAD_FORMAT_ERROR };
		bytes_read += read_res.length;
		*pos_in_file += read_res.length;
	} while(bytes_read < sizeof(ElfHeader));

	if(!(header.ident.magic[0] == 0x7f
				&& header.ident.magic[1] == 'E'
				&& header.ident.magic[2] == 'L'
				&& header.ident.magic[3] == 'F'))
		return (ElfHeaderInfo) { .status = ELF_LOAD_FORMAT_ERROR };

	if(header.ident.nident != 16)	// Wrong size for ident
		return (ElfHeaderInfo) { .status = ELF_LOAD_FORMAT_ERROR };

	if(header.ident.class != 1)	// 32 bit
		return (ElfHeaderInfo) { .status = ELF_LOAD_FORMAT_ERROR };

	if(header.ident.data_encoding != 1)	// LSB
		return (ElfHeaderInfo) { .status = ELF_LOAD_FORMAT_ERROR };

	if(header.type != 2)	// executable
		return (ElfHeaderInfo) { .status = ELF_LOAD_FORMAT_ERROR };

	if(header.machine != 40)	// ARM/Thumb
		return (ElfHeaderInfo) { .status = ELF_LOAD_FORMAT_ERROR };

	if(header.version != 1)	// current version
		return (ElfHeaderInfo) { .status = ELF_LOAD_FORMAT_ERROR };

	return (ElfHeaderInfo) {
		.entry_point = header.entry,
		.program_header_start = header.program_offset,
		.program_header_entry_size = header.program_header_entry_size,
		.program_header_entry_number = header.program_header_entry_number,
		.status = ELF_LOAD_OK
	};
}
