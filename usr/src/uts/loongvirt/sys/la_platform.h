#ifndef _SYS_LA_PLATFORM_H
#define	_SYS_LA_PLATFORM_H

#include <sys/la_boot.h>
#include <sys/memlist.h>

#define	LA_HEAP_START	(LA_KERNEL_BASE + (1UL << 32))
#define	LA_HEAP_END	(LA_HEAP_START + (1UL << 30))
#define	LA_SEGMAP_SIZE	(16UL << 20)
#define	LA_SEGMAP_START	(LA_HEAP_START - LA_SEGMAP_SIZE)
#define	LA_PLATFORM_MODULE_PATH	"/platform/loongvirt/kernel"
#define	LA_PLATFORM_KERNEL_PATH	LA_PLATFORM_MODULE_PATH "/unix"
#define	LA_UART_BASE	0x1fe001e0UL
#define	LA_UART_SIZE	8
#define	LA_UART_IRQ	2
#define	LA_DEVICE_PIL	7
#define	LA_PCIE_IRQ_BASE	16
#define	LA_PCIE_IRQ_COUNT	4
#define	LA_PCIE_ECAM_BASE	0x20000000UL
#define	LA_PCIE_ROOT_BUS_SIZE	0x100000UL
#define	LA_PCIE_MMIO_BASE	0x40000000UL
#define	LA_PCIE_MMIO_SIZE	0x40000000UL

extern __attribute__((visibility("hidden"))) memlist_t *la_phys_avail;
extern __attribute__((visibility("hidden"))) uint64_t la_avail_pages;
extern __attribute__((visibility("hidden"))) struct efi_fb la_framebuffer;
extern __attribute__((visibility("hidden"))) char la_boot_stack[];
extern __attribute__((visibility("hidden"))) char la_boot_stack_top[];

extern void la_bootmem_init(const struct la_boot_info *, uint64_t);
extern uint64_t la_bootmem_alloc(size_t);
extern void la_bootmem_seal(void);
extern void la_bootops_init(uint64_t, uint64_t);
extern boolean_t la_boot_archive_range(uint64_t *, uint64_t *);
extern boolean_t la_boot_archive_mount(void);
extern void la_boot_archive_check(void);
extern uint64_t la_boot_tlb_entry(uintptr_t);
extern void la_boot_krtld_test(void);
extern void la_boot_switch_test(void);
extern void la_boot_mp_discover(const struct la_boot_info *);
extern void la_boot_mp_probe(void);
extern void la_bootpages_init(void);
extern void la_early_time_init(void);
extern void la_intr_thread(int, void (*)(int));
extern void la_device_set_intr(uint_t, void (*)(int), boolean_t);
extern uint32_t la_device_pending(void);
extern void la_device_intr(void);
struct page;
extern struct page *la_bootpage_alloc(void);
extern void la_bootpage_release(struct page *);
extern void la_page_lists_verify(pgcnt_t);
struct la_boot_mmu;
extern void la_hat_init(struct la_boot_mmu *);
extern uint64_t la_hat_pt_alloc(void);
extern void la_hat_pt_free(uint64_t);
struct regs;
extern boolean_t la_hat_access_trap(struct regs *);
extern void la_mlsetup(struct regs *);
extern _Noreturn void la_user_enter(struct regs *);
extern void la_boot_user_test(void);
extern void la_boot_user_trap(struct regs *);
extern _Noreturn void la_boot_fail(const char *);

#endif
