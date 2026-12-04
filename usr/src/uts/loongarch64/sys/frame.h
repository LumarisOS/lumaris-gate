#ifndef _SYS_FRAME_H
#define	_SYS_FRAME_H

#include <sys/regset.h>

struct frame {
	greg_t fr_savfp;
	greg_t fr_savpc;
};

typedef struct la_sigframe {
	struct frame lsf_frame;
	greg_t lsf_signo;
	greg_t lsf_reserved;
} la_sigframe_t;

#endif
