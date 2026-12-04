#ifndef __PROCESSOR_BIND_H__
#define	__PROCESSOR_BIND_H__

#define	MDE_CPU_LOONGARCH64
#define	EFIAPI

typedef unsigned long long UINT64;
typedef long long INT64;
typedef unsigned int UINT32;
typedef int INT32;
typedef unsigned short UINT16;
typedef unsigned short CHAR16;
typedef short INT16;
typedef unsigned char UINT8;
typedef signed char INT8;
typedef unsigned char BOOLEAN;
typedef char CHAR8;
typedef UINT64 UINTN;
typedef INT64 INTN;

#define	MAX_BIT		0x8000000000000000ULL
#define	MAX_2_BITS	0xc000000000000000ULL
#define	MAX_ADDRESS	0xffffffffffffffffULL
#define	MAX_ALLOC_ADDRESS 0xffffffffffffULL
#define	MAX_INTN	0x7fffffffffffffffLL
#define	MIN_INTN	(-MAX_INTN - 1)
#define	MAX_UINTN	MAX_ADDRESS
#define	CPU_STACK_ALIGNMENT 16
#define	DEFAULT_PAGE_ALLOCATION_GRANULARITY 0x1000
#define	RUNTIME_PAGE_ALLOCATION_GRANULARITY 0x10000

#endif
