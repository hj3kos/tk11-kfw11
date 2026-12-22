OUTPUT_FORMAT("elf32-littlearm")
ENTRY(boot_entry)
SECTIONS {
    . = 0x8000;
    .hdrpad : { . = 0x200; }
    .text 0x8000+0x200 : { *(.textstart) *(.text*) }
    .rodata : { *(.rodata*) }
    . = ALIGN(4);
    __data_load = .;                       /* LMA: initializers stay in flash, right after .rodata */
    .data 0x20001000 : AT(__data_load) {   /* VMA: runtime copy lives in SRAM */
        __data_start = .;
        *(.data*)
        __data_end = .;
    }
    .bss : {
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        __bss_end = .;
    }
}
