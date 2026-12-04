ENTRY(_start)

PHDRS {
	interpreter PT_INTERP;
	text PT_LOAD FILEHDR PHDRS FLAGS(5);
	dynamic PT_DYNAMIC;
}

SECTIONS {
	. = SIZEOF_HEADERS;
	.interp : { KEEP(*(.interp)) } :text :interpreter
	.dynsym : { *(.dynsym) } :text
	.dynstr : { *(.dynstr) } :text
	.hash : { *(.hash) } :text
	.text : { *(.text) } :text
	.dynamic : { *(.dynamic) } :text :dynamic
}
