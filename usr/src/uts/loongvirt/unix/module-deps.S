#include <sys/link.h>

	.section .dynamic
	.balign	8
	.macro needed path
	.pushsection .dynstr
.Lneeded\@:
	.asciz	"\path"
	.popsection
	.quad	DT_NEEDED, .Lneeded\@ - .Lstrings
	.endm

	.pushsection .dynstr
.Lstrings:
	.byte	0
	.popsection

#if defined(LA_MODULE_DEPS)
	LA_MODULE_DEPS
#elif defined(LA_MODULE_SPECFS) || defined(LA_MODULE_PIPE)
	needed fs/fifofs
#elif defined(LA_MODULE_DEV)
	needed fs/devfs
	needed misc/dls
#elif defined(LA_MODULE_DLD)
	needed misc/dls
	needed misc/mac
#elif defined(LA_MODULE_DLS)
	needed misc/mac
#elif defined(LA_MODULE_CONSCONFIG)
	needed dacf/consconfig_dacf
#elif defined(LA_MODULE_CONSKBD)
	needed misc/kbtrans
#elif defined(LA_MODULE_WC)
	needed misc/tem
	needed dacf/consconfig_dacf
#elif defined(LA_MODULE_UFS)
	needed fs/specfs
	needed misc/fssnap_if
#elif defined(LA_MODULE_ZFS)
	needed fs/specfs
	needed crypto/swrand
	needed misc/kcf
	needed misc/sha2
	needed misc/skein
	needed misc/edonr
#elif defined(LA_MODULE_DIGEST)
	needed misc/kcf
#elif defined(LA_MODULE_SWRAND)
	needed misc/kcf
	needed misc/sha1
#elif defined(LA_MODULE_RANDOM)
	needed misc/kcf
#elif defined(LA_MODULE_TS)
	needed sched/TS_DPTBL
#elif defined(LA_MODULE_VIOBLK)
	needed misc/virtio
	needed drv/blkdev
#elif defined(LA_MODULE_BLKDEV)
	needed misc/cmlb
#else
#error Missing module dependencies
#endif
	.quad	DT_NULL, 0
