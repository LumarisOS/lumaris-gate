#include <sys/cmn_err.h>
#include <sys/kobj_impl.h>
#include <sys/la_platform.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <vm/seg_kmem.h>

void
mach_modpath(char *path, const char *filename)
{
	path[0] = '\0';
	if (strcmp(filename, LA_PLATFORM_KERNEL_PATH) == 0)
		(void) strcpy(path, LA_PLATFORM_MODULE_PATH);
}

void
kobj_vmem_init(vmem_t **text, vmem_t **data)
{
	*text = vmem_create("module_text", NULL, 0, PAGESIZE, segkmem_alloc,
	    segkmem_free, heaptext_arena, 0, VM_SLEEP);
	*data = vmem_create("module_data", NULL, 0, 1, segkmem_alloc,
	    segkmem_free, heap_arena, 0, VM_SLEEP);
}

caddr_t
kobj_text_alloc(vmem_t *arena, size_t size)
{
	return (vmem_alloc(arena, size, VM_SLEEP | VM_BESTFIT));
}

void
do_hotinlines(struct module *mp)
{
	VERIFY(mp->hi_calls == NULL);
}

void
kobj_texthole_free(caddr_t addr, size_t size)
{
	panic("unexpected LoongArch module text hole at %p (%lu bytes)",
	    (void *)addr, (ulong_t)size);
}
