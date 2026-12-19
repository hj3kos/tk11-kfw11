OUTPUT_FORMAT("elf32-littlearm")
ENTRY(boot_entry)
SECTIONS {
    . = 0x8000;
    .hdrpad : { . = 0x200; } 
    .text 0x8000+0x200 : { *(.textstart) *(.text*) }
    .rodata : { *(.rodata*) }
    .bss : { *(.bss*) }
}
