#define	RTLD_FILTER(name)	\
	.globl name;		\
	.type name, @function;	\
name:;				\
	.size name, 0

	.struct 0
	RTLD_FILTER(dladdr)
	RTLD_FILTER(dladdr1)
	RTLD_FILTER(dlclose)
	RTLD_FILTER(dldump)
	RTLD_FILTER(dlerror)
	RTLD_FILTER(dlinfo)
	RTLD_FILTER(dlmopen)
	RTLD_FILTER(dlopen)
	RTLD_FILTER(dlsym)
	RTLD_FILTER(_dladdr)
	RTLD_FILTER(_dladdr1)
	RTLD_FILTER(_dlclose)
	RTLD_FILTER(_dldump)
	RTLD_FILTER(_dlerror)
	RTLD_FILTER(_dlinfo)
	RTLD_FILTER(_dlmopen)
	RTLD_FILTER(_dlopen)
	RTLD_FILTER(_dlsym)
	RTLD_FILTER(_ld_libc)

	.section .note.GNU-stack,"",@progbits
