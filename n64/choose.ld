/* choose.c sits at 3 MB: in both consoles' memory, and where neither program is loaded. */
ENTRY(_start)
PHDRS { all PT_LOAD FLAGS(7); }
SECTIONS
{
  . = 0x80300000;
  choose_start = .;
  .all : { *(.text.first) *(.text*) *(.rodata*) *(.data*) *(.bss*) *(COMMON) . = ALIGN(16); BYTE(0) . = ALIGN(16); } :all
  choose_end = ALIGN(. + 0x1000, 16);
  /DISCARD/ : { *(.reginfo) *(.MIPS.*) *(.pdr) *(.comment) *(.gnu.attributes) *(.mdebug*) *(.note*) }
}
