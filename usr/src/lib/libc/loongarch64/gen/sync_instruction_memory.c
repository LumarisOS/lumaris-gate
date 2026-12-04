#include <sys/types.h>

void
sync_instruction_memory(caddr_t address, size_t size)
{
	(void) address;
	(void) size;
	__asm__ volatile ("dbar 0; ibar 0" ::: "memory");
}
