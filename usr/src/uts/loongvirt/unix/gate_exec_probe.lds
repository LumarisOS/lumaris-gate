ENTRY(_start)

#ifndef PROBE_LOAD_VADDR
#define PROBE_LOAD_VADDR 0
#endif

PHDRS {
#ifdef PROBE_PT_PHDR
	headers PT_PHDR PHDRS FLAGS(4);
#endif
	interpreter PT_INTERP;
	text PT_LOAD FILEHDR PHDRS FLAGS(5);
	dynamic PT_DYNAMIC;
}

SECTIONS {
	. = PROBE_LOAD_VADDR + SIZEOF_HEADERS;
	.interp : { KEEP(*(.interp)) } :text :interpreter
	.dynsym : { *(.dynsym) } :text
	.dynstr : { *(.dynstr) } :text
	.hash : { *(.hash) } :text
	.text : { *(.text) } :text
	.dynamic : { *(.dynamic) } :text :dynamic
}
