#include <sys/bootconf.h>
#include <sys/cmn_err.h>
#include <sys/kobj_impl.h>
#include <sys/la_mmu.h>
#include <sys/la_platform.h>
#include <sys/la_reloc.h>
#include <sys/param.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>
#include <vm/as.h>
#include <vm/hat.h>
#include <vm/page.h>
#include <vm/seg_kmem.h>

extern char la_krtld_fixture_start[], la_krtld_fixture_end[];

const unsigned long la_fixture_target_value = LA_BOOT_MAGIC;

unsigned long
la_fixture_target_call(unsigned long arg)
{
	return (arg + 1);
}

static const void *
fixture_bytes(size_t offset, size_t size)
{
	const size_t length = la_krtld_fixture_end - la_krtld_fixture_start;

	if (offset > length || size > length - offset)
		la_boot_fail("krtld fixture ELF bounds");
	return (la_krtld_fixture_start + offset);
}

static Sym *
fixture_symbol(struct module *mp, const Shdr *strings, const char *name)
{
	const char *names = fixture_bytes(strings->sh_offset, strings->sh_size);
	Sym *symbols = (Sym *)mp->symtbl;
	const size_t length = strlen(name) + 1;

	for (uint_t index = 1; index < mp->nsyms; index++) {
		const size_t offset = symbols[index].st_name;

		if (offset <= strings->sh_size &&
		    length <= strings->sh_size - offset &&
		    strncmp(name, names + offset, length) == 0)
			return (&symbols[index]);
	}
	la_boot_fail("krtld fixture symbol missing");
}

static void
fixture_layout(struct module *mp, Shdr *sections, vmem_t *text_arena,
    vmem_t *data_arena)
{
	struct proginfo text = { 0 }, data = { 0 }, unused = { 0 };
	uintptr_t text_next, data_next;

	if (get_progbits_size(mp, &text, &data, &unused) != 0 ||
	    text.size == 0 || data.size == 0)
		la_boot_fail("krtld fixture section layout");
	mp->text_size = text.size + text.align;
	mp->data_size = data.size + data.align;
	mp->text = kobj_text_alloc(text_arena, mp->text_size);
	mp->data = vmem_alloc(data_arena, mp->data_size, VM_SLEEP | VM_BESTFIT);
	if (mp->text == NULL || mp->data == NULL ||
	    !vmem_contains(heaptext_arena, mp->text, mp->text_size))
		la_boot_fail("krtld fixture section allocation");
	text_next = ALIGN((uintptr_t)mp->text, text.align);
	data_next = ALIGN((uintptr_t)mp->data, data.align);
	for (uint_t index = 1; index < mp->shnum; index++) {
		Shdr *section = &sections[index];
		uintptr_t *next;

		if (section->sh_type == SHT_SYMTAB) {
			if (mp->symhdr != NULL)
				la_boot_fail("krtld fixture duplicate symbol table");
			mp->symhdr = section;
			mp->symtbl_section = index;
		}
		if (!(section->sh_flags & SHF_ALLOC)) {
			if (section->sh_type == SHT_RELA && section->sh_size != 0) {
				const void *rela = fixture_bytes(section->sh_offset,
				    section->sh_size);
				void *copy = kobj_alloc(section->sh_size, KM_WAIT);

				bcopy(rela, copy, section->sh_size);
				section->sh_addr = (Addr)copy;
			}
			continue;
		}
		next = section->sh_flags & SHF_WRITE ? &data_next : &text_next;
		section->sh_addr = ALIGN(*next, section->sh_addralign);
		*next = section->sh_addr + section->sh_size;
		if (section->sh_size == 0)
			continue;
		if (section->sh_type == SHT_NOBITS)
			bzero((void *)section->sh_addr, section->sh_size);
		else
			bcopy(fixture_bytes(section->sh_offset, section->sh_size),
			    (void *)section->sh_addr, section->sh_size);
	}
}

static void
fixture_boot_properties(void)
{
	char filename[MAXPATHLEN];
	char path[MAXPATHLEN];
	char args[1];

	if (BOP_GETPROPLEN(bootops, "whoami") != sizeof (LA_PLATFORM_KERNEL_PATH) ||
	    BOP_GETPROP(bootops, "whoami", filename) != 0 ||
	    BOP_GETPROPLEN(bootops, "module-path") !=
	    sizeof (LA_PLATFORM_MODULE_PATH) ||
	    BOP_GETPROP(bootops, "module-path", path) != 0 ||
	    strcmp(path, LA_PLATFORM_MODULE_PATH) != 0 ||
	    BOP_GETPROPLEN(bootops, "bootargs") != sizeof (args) ||
	    BOP_GETPROP(bootops, "bootargs", args) != 0 || args[0] != '\0')
		la_boot_fail("missing krtld boot properties");
	mach_modpath(path, filename);
	if (strcmp(path, LA_PLATFORM_MODULE_PATH) != 0)
		la_boot_fail("invalid platform module path");
}

void
la_boot_krtld_test(void)
{
	const uint64_t protmask = LA_PTE_VALID | LA_PTE_DIRTY | LA_PTE_NX;
	struct module mp = { 0 };
	Shdr sections[32];
	Sym symbols[32];
	const Shdr *strings;
	Sym *target_call, *target_value, *run_sym, *ro_sym, *rw_sym;
	char filename[] = "loongarch64 ET_REL fixture";
	vmem_t *text_arena, *data_arena;
	page_t *text_page, *ro_page, *data_page;
	unsigned long (*run)(unsigned long);
	unsigned long (*volatile *rw)(unsigned long);
	const unsigned long *const volatile *ro;

	fixture_boot_properties();
	bcopy(fixture_bytes(0, sizeof (mp.hdr)), &mp.hdr, sizeof (mp.hdr));
	if (strncmp((const char *)mp.hdr.e_ident, ELFMAG, SELFMAG) != 0 ||
	    !elf_mach_ok(&mp.hdr) || mp.hdr.e_type != ET_REL ||
	    mp.hdr.e_shnum == 0 || mp.hdr.e_shnum > ARRAY_SIZE(sections))
		la_boot_fail("krtld fixture ELF header");
	mp.shnum = mp.hdr.e_shnum;
	mp.shdrs = (char *)sections;
	mp.filename = filename;
	bcopy(fixture_bytes(mp.hdr.e_shoff, mp.shnum * sizeof (Shdr)),
	    sections, mp.shnum * sizeof (Shdr));
	kobj_vmem_init(&text_arena, &data_arena);
	fixture_layout(&mp, sections, text_arena, data_arena);
	if (mp.symhdr == NULL || mp.symhdr->sh_entsize != sizeof (Sym) ||
	    mp.symhdr->sh_size > sizeof (symbols) ||
	    mp.symhdr->sh_size % sizeof (Sym) != 0 ||
	    mp.symhdr->sh_link >= mp.shnum)
		la_boot_fail("krtld fixture symbol table");
	strings = &sections[mp.symhdr->sh_link];
	if (strings->sh_type != SHT_STRTAB || strings->sh_size == 0)
		la_boot_fail("krtld fixture string table");
	mp.strings = (char *)fixture_bytes(strings->sh_offset, strings->sh_size);
	if (mp.strings[strings->sh_size - 1] != '\0')
		la_boot_fail("krtld fixture string table is not terminated");
	bcopy(fixture_bytes(mp.symhdr->sh_offset, mp.symhdr->sh_size),
	    symbols, mp.symhdr->sh_size);
	mp.symtbl = (char *)symbols;
	mp.nsyms = mp.symhdr->sh_size / sizeof (Sym);
	target_call = fixture_symbol(&mp, strings, "la_fixture_target_call");
	target_value = fixture_symbol(&mp, strings, "la_fixture_target_value");
	run_sym = fixture_symbol(&mp, strings, "la_fixture_run");
	ro_sym = fixture_symbol(&mp, strings, "la_fixture_ro");
	rw_sym = fixture_symbol(&mp, strings, "la_fixture_rw");
	for (uint_t index = 1; index < mp.nsyms; index++) {
		Sym *sym = &symbols[index];

		if (sym->st_name >= strings->sh_size)
			la_boot_fail("krtld fixture symbol name");
		if (sym->st_shndx == SHN_UNDEF || sym->st_shndx == SHN_ABS)
			continue;
		if (sym->st_shndx >= mp.shnum ||
		    sym->st_value > sections[sym->st_shndx].sh_size)
			la_boot_fail("krtld fixture symbol address");
		sym->st_value += sections[sym->st_shndx].sh_addr;
	}
	if (la_kobj_relocate_module(&mp) == 0 ||
	    (mp.flags & KOBJ_RELOCATED) != 0)
		la_boot_fail("krtld accepted unresolved strong symbol");
	(void) *(volatile uint8_t *)run_sym->st_value;
	if ((la_boot_tlb_entry(run_sym->st_value) & protmask) != protmask)
		la_boot_fail("unrelocated krtld fixture is not RW/NX");
	if (kobj_resolve_module(&mp) != 0 ||
	    target_call->st_shndx != SHN_ABS ||
	    target_call->st_value != (uintptr_t)la_fixture_target_call ||
	    target_value->st_shndx != SHN_ABS ||
	    target_value->st_value != (uintptr_t)&la_fixture_target_value)
		la_boot_fail("fixture cannot resolve running unix symbols");
	if (do_relocations(&mp) != 0 ||
	    (mp.flags & KOBJ_RELOCATED) == 0 || la_kobj_relocate_module(&mp) == 0)
		la_boot_fail("krtld fixture relocation");
	run = (void *)run_sym->st_value;
	ro = (void *)ro_sym->st_value;
	rw = (void *)rw_sym->st_value;
	if (*ro != &la_fixture_target_value || *rw != la_fixture_target_call ||
	    run(6) != (la_fixture_target_value ^ 7) || (*rw)(10) != 11)
		la_boot_fail("krtld fixture relocated values or execution");
	if ((la_boot_tlb_entry(run_sym->st_value) & protmask) != LA_PTE_VALID ||
	    (la_boot_tlb_entry(ro_sym->st_value) & protmask) !=
	    (LA_PTE_VALID | LA_PTE_NX) ||
	    (la_boot_tlb_entry(rw_sym->st_value) & protmask) != protmask)
		la_boot_fail("krtld fixture section protections");
	text_page = page_numtopp_nolock(hat_getpfnum(kas.a_hat,
	    (caddr_t)run_sym->st_value));
	ro_page = page_numtopp_nolock(hat_getpfnum(kas.a_hat,
	    (caddr_t)ro_sym->st_value));
	data_page = page_numtopp_nolock(hat_getpfnum(kas.a_hat,
	    (caddr_t)rw_sym->st_value));
	if (text_page == NULL || ro_page == NULL || data_page == NULL)
		la_boot_fail("krtld fixture backing pages are not managed");
	vmem_free(data_arena, mp.data, mp.data_size);
	vmem_free(text_arena, mp.text, mp.text_size);
	if (hat_probe(kas.a_hat, (caddr_t)run_sym->st_value) ||
	    hat_probe(kas.a_hat, (caddr_t)ro_sym->st_value) ||
	    hat_probe(kas.a_hat, (caddr_t)rw_sym->st_value) ||
	    !PP_ISFREE(text_page) || !PP_ISFREE(ro_page) || !PP_ISFREE(data_page) ||
	    vmem_size(text_arena, VMEM_ALLOC | VMEM_FREE) != 0 ||
	    vmem_size(data_arena, VMEM_ALLOC | VMEM_FREE) != 0)
		la_boot_fail("krtld fixture page reclamation");
	vmem_destroy(data_arena);
	vmem_destroy(text_arena);
	printf("Lumaris: toolchain ET_REL relocation and section permissions OK\n");
}
