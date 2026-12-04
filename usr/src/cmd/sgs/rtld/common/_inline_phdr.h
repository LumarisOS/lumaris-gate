#ifndef	_RTLD_INLINE_PHDR_H
#define	_RTLD_INLINE_PHDR_H

#include <sys/auxv.h>
#include <_rtld.h>

/*
 * PT_PHDR identifies the table's file offset and link-time address.
 * Without it, exec supplies AT_PHDR only when the ELF header and
 * immediately following table are mapped by the first PT_LOAD.
 */
static inline Ehdr *
exec_phdr(const auxv_t *auxv, const Phdr *phdr, Addr *base)
{
	size_t phnum = 0, phent = 0;
	const Phdr *pptr;
	Ehdr *ehdr;
	Addr vaddr;
	size_t ndx;

	for (; auxv->a_type != AT_NULL; auxv++) {
		if (auxv->a_type == AT_PHNUM)
			phnum = auxv->a_un.a_val;
		else if (auxv->a_type == AT_PHENT)
			phent = auxv->a_un.a_val;
	}
	if (phnum == 0 || phent < sizeof (Phdr))
		return (NULL);

	for (ndx = 0; ndx < phnum; ndx++) {
		pptr = (const Phdr *)((uintptr_t)phdr + ndx * phent);
		if (pptr->p_type == PT_PHDR) {
			ehdr = (Ehdr *)((uintptr_t)phdr - pptr->p_offset);
			vaddr = pptr->p_vaddr;
			break;
		}
		if (pptr->p_type == PT_LOAD) {
			ehdr = (Ehdr *)((uintptr_t)phdr - sizeof (Ehdr));
			vaddr = pptr->p_vaddr + sizeof (Ehdr);
			break;
		}
	}
	if (ndx == phnum)
		return (NULL);

	*base = ehdr->e_type == ET_EXEC ? 0 : (Addr)phdr - vaddr;
	return (ehdr);
}

#endif	/* _RTLD_INLINE_PHDR_H */
