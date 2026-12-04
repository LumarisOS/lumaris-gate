#ifndef _SYS_KDI_MACHIMPL_H
#define	_SYS_KDI_MACHIMPL_H

typedef struct kdi_mach {
	void (*mkdi_reboot)(void);
} kdi_mach_t;

#endif
