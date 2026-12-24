OUTPUT_FORMAT("elf64-littleaarch64")
ENTRY(myroot)
SECTIONS {
  . = 0x543c;
  .text.s1 : { *(.text.myroot) }
  . = 0x6000;
  .text.s2 : { *(.text.stage2) *(.text*) *(.pad) }
  .rodata : { *(.rodata*) }
  .data : { *(.data*) }
  .bss : { *(.bss*) *(COMMON) }
}
