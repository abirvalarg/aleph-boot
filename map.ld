ENTRY(vectors);

MEMORY {
    RAM (rwx) : ORIGIN = 0x402f0400, LENGTH = 109K
}

SECTIONS {
    .text : {
        KEEP(*(.text.vectors))
        *(.text*)
    } > RAM

    .rodata : {
        *(.rodata*)
    } > RAM

    .data : {
        *(.data*)
        *(.bss*)
		HEAP_START = ALIGN(4);
    } > RAM
}

HEAP_END = ORIGIN(RAM) + LENGTH(RAM);
