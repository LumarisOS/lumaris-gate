#include <sys/byteorder.h>

#include <libelf.h>
#include <rtld_db.h>
#include "_rtld_db.h"
#include "msg.h"

#define	PCALAU12I_T1	0x1a00000dU
#define	ADDI_D_T1_T1	0x02c001adU
#define	LD_D_T2_T1	0x28c001aeU
#define	JIRL_ZERO_T2	0x4c0001c0U
#define	IMM20_MASK	(0xfffffU << 5)
#define	IMM12_MASK	(0xfffU << 10)

rd_err_e
plt64_resolution(rd_agent_t *rap, psaddr_t pc, lwpid_t lwpid,
    psaddr_t pltbase, rd_plt_info_t *rpi)
{
	uint32_t insns[LA_PLT_ENTSIZE / sizeof (uint32_t)];
	uintptr_t offset, page, slot, got, target;
	int32_t hi, lo;
	uint64_t raw_target;
	rd_err_e error;

	(void) lwpid;
	if (pc < pltbase || ((pc | pltbase) & 3) != 0 ||
	    (offset = pc - pltbase) < LA_PLT_RESERVSZ)
		return (RD_ERR);
	slot = pc - (offset - LA_PLT_RESERVSZ) % LA_PLT_ENTSIZE;
	if (ps_pread(rap->rd_psp, slot, insns, sizeof (insns)) != PS_OK) {
		LOG(ps_plog(MSG_ORIG(MSG_DB_READFAIL_2), EC_ADDR(slot)));
		return (RD_ERR);
	}

	for (size_t index = 0; index < sizeof (insns) / sizeof (insns[0]); index++)
		insns[index] = LE_32(insns[index]);
	if ((insns[0] & ~IMM20_MASK) != PCALAU12I_T1 ||
	    (insns[1] & ~IMM12_MASK) != ADDI_D_T1_T1 ||
	    insns[2] != LD_D_T2_T1 || insns[3] != JIRL_ZERO_T2)
		return (RD_ERR);

	hi = (insns[0] & IMM20_MASK) >> 5;
	lo = (insns[1] & IMM12_MASK) >> 10;
	if (hi >= 0x80000)
		hi -= 0x100000;
	if (lo >= 0x800)
		lo -= 0x1000;
	page = slot & ~(uintptr_t)0xfff;
	got = page + (int64_t)hi * 0x1000 + lo;
	if ((got & (LA_GOT_ENTSIZE - 1)) != 0)
		return (RD_ERR);
	if (ps_pread(rap->rd_psp, got, &raw_target, sizeof (raw_target)) != PS_OK) {
		LOG(ps_plog(MSG_ORIG(MSG_DB_READFAIL_2), EC_ADDR(got)));
		return (RD_ERR);
	}
	target = LE_64(raw_target);

	if (rtld_db_version >= RD_VERSION3) {
		rpi->pi_flags = 0;
		rpi->pi_baddr = 0;
	}
	if (target == pltbase) {
		error = rd_binder_exit_addr(rap, MSG_ORIG(MSG_SYM_RTBIND),
		    &rpi->pi_target);
		if (error != RD_OK)
			return (error);
		rpi->pi_skip_method = RD_RESOLVE_TARGET_STEP;
		rpi->pi_nstep = 1;
	} else {
		rpi->pi_skip_method = RD_RESOLVE_STEP;
		rpi->pi_nstep = (LA_PLT_ENTSIZE - (pc - slot)) / sizeof (insns[0]);
		rpi->pi_target = 0;
		if (rtld_db_version >= RD_VERSION3) {
			rpi->pi_flags = RD_FLG_PI_PLTBOUND;
			rpi->pi_baddr = target;
		}
	}
	return (RD_OK);
}
