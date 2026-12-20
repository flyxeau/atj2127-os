/* RAM payload layout. 0xbfc18000 adfus, 0xbfc1a000..0xbfc24000 framebuffer (gfx.h),
 * big payloads at 0xbfc24000 (image + bss up to 0xbfc34000), adfus stack grows down
 * from 0xbfc3fe00. Small payloads still go to 0xbfc1e000. */
OUTPUT_FORMAT("elf32-tradlittlemips")
OUTPUT_ARCH(mips)
ENTRY(_start)
IMAGE_SIZE = 0x10000;
SECTIONS {
	. = IMAGE_START;
	.text : {
		*(.text._start) *(.text .text.*)
		*(.rodata .rodata.*)
		*(.data .data.*)
	}
	__bss_start = .;
	.bss : { *(.sbss*) *(.bss .bss.*) *(COMMON) }
	__image_end = .;
	ASSERT(__image_end - IMAGE_START <= IMAGE_SIZE, "payload too big")
	/DISCARD/ : { *(.MIPS.abiflags) *(.reginfo) *(.comment) *(.pdr) *(.gnu.attributes) *(.mdebug*) }
}
