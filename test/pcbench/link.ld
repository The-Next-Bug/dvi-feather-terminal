/* letni-pc's CPU benchmark (bd adn.13): a part as a flat binary at BASE,
   its entry first. */
ENTRY(_start)
SECTIONS {
	. = BASE;
	.text : { *(.text.entry) *(.text*) }
	.rodata : { *(.rodata*) }
	.data : { *(.data*) }
	. = ALIGN(4);
	__bss_start = .;
	.bss : { *(.bss*) *(COMMON) }
	__bss_end = .;
	/DISCARD/ : { *(.note*) *(.comment) *(.eh_frame*) }
}
