#ifndef _LIBLD_LOONGARCH64_PLT_H
#define	_LIBLD_LOONGARCH64_PLT_H

#include <sys/byteorder.h>
#include <loongarch64/machdep_loongarch64.h>

static int
loongarch64_plt_write(void *buf, uint64_t pc, uint64_t got, int reserved)
{
	static const uint32_t plt0[] = {
		0x1a00000f, 0x02c001ef, 0x0011bdad, 0x02c001ad |
		    ((-(LA_GOT_RESERVED * LA_GOT_ENTSIZE) & 0xfff) << 10),
		0x002c35ad, 0x28c001ec | ((LA_GOT_LINKMAP * LA_GOT_ENTSIZE) << 10),
		0x28c001ee | ((LA_GOT_BINDER * LA_GOT_ENTSIZE) << 10), 0x4c0001c0
	};
	static const uint32_t pltn[] = {
		0x1a00000d, 0x02c001ad, 0x28c001ae, 0x4c0001c0
	};
	const uint32_t *code = reserved ? plt0 : pltn;
	const size_t size = reserved ? sizeof (plt0) : sizeof (pltn);
	const uint64_t delta = ((got + 0x800) & ~0xfffULL) - (pc & ~0xfffULL);
	uint32_t *insns = buf;

	if ((pc & 3) != 0 || (got & (LA_GOT_ENTSIZE - 1)) != 0 ||
	    delta + 0x80000000ULL >= 0x100000000ULL)
		return (0);

	for (size_t index = 0; index < size / sizeof (*code); index++)
		insns[index] = LE_32(code[index]);
	insns[0] = LE_32(code[0] | (((delta >> 12) & 0xfffff) << 5));
	insns[1] = LE_32(code[1] | ((got & 0xfff) << 10));
	return (1);
}

#endif
