MEMORY { C (rx): ORIGIN = 0x00000000, LENGTH = 4M  R (rwx): ORIGIN = 0x20000000, LENGTH = 4M }
ENTRY(Reset)
SECTIONS { .v : { KEEP(*(.v)) } >C .text : { *(.text*) *(.rodata*) *(.ARM.ex*) . = ALIGN(4); } >C .data : { *(.data*) . = ALIGN(4); } >R AT>C  .bss : { *(.bss*) *(COMMON) . = ALIGN(8); end = .; } >R
 _sd = ADDR(.data); _ed = ADDR(.data)+SIZEOF(.data); _ld = LOADADDR(.data); _sb = ADDR(.bss); _eb = ADDR(.bss)+SIZEOF(.bss); }
