#include <sys/types.h>
#include <sys/systm.h>

unsigned int
ip_ocsum(ushort_t *words, int count, unsigned int sum)
{
	uint64_t partial = sum;

	for (int index = 0; index < count; index++)
		partial += words[index];
	while (partial >> 16)
		partial = (partial & 0xffff) + (partial >> 16);
	return (partial);
}
