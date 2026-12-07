#include <sys/errno.h>
#include <sys/la_modstubs.h>

	.macro module name, namespace
	.data
.L\name\()_name:
	.asciz "\namespace/\name"
	.balign 8
	.globl \name\()_modinfo
	.type \name\()_modinfo, @object
\name\()_modinfo:
	.quad .L\name\()_name
	.quad 0
	.endm

	.macro end_module name
	.quad 0
	.size \name\()_modinfo, . - \name\()_modinfo
	.endm

	.macro stub module, name, fallback, flags=LA_MODS_NOUNLOAD, stackarg=0
	.data
.L\name\()_info:
	.if (\flags & (LA_MODS_NOUNLOAD | LA_MODS_WEAK))
	.quad \fallback
	.else
	.quad mod_hold_stub
	.endif
	.quad \module\()_modinfo
	.quad \name
	.quad \fallback
	.word \flags
	.word 0
	.pushsection .text.modstubs, "ax", @progbits
	.globl \name
	.type \name, @function
\name:
	la.local $t0, .L\name\()_info
	ld.w	$t1, $t0, LA_MODS_FLAGS
	andi	$t1, $t1, LA_MODS_INSTALLED
	.if (\flags & LA_MODS_WEAK) && (\flags & LA_MODS_NOUNLOAD)
	beqz	$t1, .Lmodstub_fallback
	b	.Lmodstub_installed
	.else
	.if (\flags & LA_MODS_WEAK)
	beqz	$t1, .Lmodstub_fallback
	.elseif (\flags & LA_MODS_NOUNLOAD)
	bnez	$t1, .Lmodstub_installed
	.endif
	.if \stackarg
	ld.d	$t3, $sp, 0
	.endif
	b	.Lmodstub_hold
	.endif
	.size \name, . - \name
	.popsection
	.endm

	.text
.Lmodstub_fallback:
	ld.d	$t1, $t0, LA_MODS_FALLBACK
	jr	$t1
.Lmodstub_installed:
	dbar	0
	ld.d	$t1, $t0, LA_MODS_TARGET
	jr	$t1
.Lmodstub_hold:
	addi.d	$sp, $sp, -96
	st.d	$t3, $sp, 0
	st.d	$a0, $sp, 16
	st.d	$a1, $sp, 24
	st.d	$a2, $sp, 32
	st.d	$a3, $sp, 40
	st.d	$a4, $sp, 48
	st.d	$a5, $sp, 56
	st.d	$a6, $sp, 64
	st.d	$a7, $sp, 72
	st.d	$t0, $sp, 80
	st.d	$ra, $sp, 88
	move	$a0, $t0
	bl	mod_hold_stub
	move	$t2, $a0
	ld.d	$t0, $sp, 80
	ld.d	$a0, $sp, 16
	ld.d	$a1, $sp, 24
	ld.d	$a2, $sp, 32
	ld.d	$a3, $sp, 40
	ld.d	$a4, $sp, 48
	ld.d	$a5, $sp, 56
	ld.d	$a6, $sp, 64
	ld.d	$a7, $sp, 72
	bnez	$t2, .Lmodstub_failed
	ld.d	$t1, $t0, LA_MODS_TARGET
	jirl	$ra, $t1, 0
	st.d	$a0, $sp, 16
	st.d	$a1, $sp, 24
	ld.d	$a0, $sp, 80
	bl	mod_release_stub
	ld.d	$a0, $sp, 16
	ld.d	$a1, $sp, 24
	ld.d	$ra, $sp, 88
	addi.d	$sp, $sp, 96
	ret
.Lmodstub_failed:
	ld.d	$ra, $sp, 88
	addi.d	$sp, $sp, 96
	b	.Lmodstub_fallback
.Lsockfs_syscall_unavailable:
	li.w	$a0, ENOSYS
	b	set_errno

	module specfs, fs
	stub specfs, common_specvp, nomod_zero
	stub specfs, makectty, nomod_zero
	stub specfs, makespecvp, nomod_zero
	stub specfs, smark, nomod_zero
	stub specfs, spec_segmap, nomod_einval, LA_MODS_NOUNLOAD, 1
	stub specfs, specfind, nomod_zero
	stub specfs, specvp, nomod_zero
	stub specfs, devi_stillreferenced, nomod_zero
	stub specfs, spec_getvnodeops, nomod_zero
	stub specfs, spec_char_map, nomod_zero, LA_MODS_NOUNLOAD, 1
	stub specfs, specvp_devfs, nomod_zero
	stub specfs, spec_assoc_vp_with_devi, nomod_void
	stub specfs, spec_hold_devi_by_vp, nomod_zero
	stub specfs, spec_snode_walk, nomod_void
	stub specfs, spec_devi_open_count, nomod_minus_one
	stub specfs, spec_is_clone, nomod_zero
	stub specfs, spec_is_selfclone, nomod_zero
	stub specfs, spec_fence_snode, nomod_minus_one
	stub specfs, spec_unfence_snode, nomod_minus_one
	end_module specfs

	module fifofs, fs
	stub fifofs, fifovp, nomod_zero
	stub fifofs, fifo_getinfo, nomod_zero
	stub fifofs, fifo_vfastoff, nomod_void
	end_module fifofs

	module devfs, fs
	stub devfs, devfs_clean, nomod_minus_one
	stub devfs, devfs_lookupname, nomod_minus_one
	stub devfs, devfs_walk, nomod_minus_one
	stub devfs, devfs_devpolicy, nomod_minus_one
	stub devfs, devfs_reset_perm, nomod_minus_one
	stub devfs, devfs_remdrv_cleanup, nomod_minus_one
	end_module devfs

	module dev, fs
	stub dev, sdev_modctl_readdir, nomod_minus_one
	stub dev, sdev_modctl_readdir_free, nomod_void
	stub dev, devname_filename_register, nomod_minus_one
	stub dev, sdev_modctl_devexists, nomod_minus_one
	stub dev, devname_profile_update, nomod_minus_one
	stub dev, sdev_devstate_change, nomod_void
	stub dev, devvt_getvnodeops, nomod_minus_one
	stub dev, devpts_getvnodeops, nomod_zero
	end_module dev

	module namefs, fs
	stub namefs, nm_unmountall, 0, 0
	stub namefs, nm_walk_mounts, nomod_zero, LA_MODS_WEAK
	end_module namefs

	module consconfig, misc
	stub consconfig, consconfig, 0, 0
	stub consconfig, consconfig_get_usb_kb_path, 0, 0
	stub consconfig, consconfig_get_usb_ms_path, 0, 0
	stub consconfig, consconfig_get_plat_fbpath, 0, 0
	stub consconfig, consconfig_console_is_ready, 0, 0
	end_module consconfig

	module strplumb, misc
	stub strplumb, strplumb, nomod_einval, 0
	stub strplumb, strplumb_load, nomod_einval, 0
	stub strplumb, strplumb_get_netdev_path, nomod_zero, 0
	end_module strplumb

	module cl_bootstrap, misc
	stub cl_bootstrap, clboot_modload, nomod_minus_one, LA_MODS_WEAK | LA_MODS_NOUNLOAD
	stub cl_bootstrap, clboot_loadrootmodules, nomod_zero, LA_MODS_WEAK | LA_MODS_NOUNLOAD
	stub cl_bootstrap, clboot_rootconf, nomod_zero, LA_MODS_WEAK | LA_MODS_NOUNLOAD
	stub cl_bootstrap, clboot_mountroot, nomod_zero, LA_MODS_WEAK | LA_MODS_NOUNLOAD
	stub cl_bootstrap, clconf_init, nomod_zero, LA_MODS_WEAK | LA_MODS_NOUNLOAD
	stub cl_bootstrap, clconf_get_nodeid, nomod_zero, LA_MODS_WEAK | LA_MODS_NOUNLOAD
	stub cl_bootstrap, clconf_maximum_nodeid, nomod_zero, LA_MODS_WEAK | LA_MODS_NOUNLOAD
	stub cl_bootstrap, cluster, nomod_zero, LA_MODS_WEAK | LA_MODS_NOUNLOAD
	end_module cl_bootstrap

	module pxfs, fs
	stub pxfs, cl_flk_state_transition_notify, nomod_zero, LA_MODS_WEAK | LA_MODS_NOUNLOAD
	end_module pxfs

	module SDC, sched
	stub SDC, sysdc_thread_enter, nomod_zero
	end_module SDC

	module zfs, fs
	stub zfs, spa_boot_init, nomod_minus_one, 0
	stub zfs, dsl_prop_get, nomod_minus_one, 0
	stub zfs, zfs_prop_to_name, nomod_zero, 0
	end_module zfs

	module sockfs, fs
	stub sockfs, so_socket, .Lsockfs_syscall_unavailable
	stub sockfs, so_socketpair, .Lsockfs_syscall_unavailable
	stub sockfs, bind, .Lsockfs_syscall_unavailable
	stub sockfs, listen, .Lsockfs_syscall_unavailable
	stub sockfs, accept, .Lsockfs_syscall_unavailable
	stub sockfs, connect, .Lsockfs_syscall_unavailable
	stub sockfs, shutdown, .Lsockfs_syscall_unavailable
	stub sockfs, recv, .Lsockfs_syscall_unavailable
	stub sockfs, recvfrom, .Lsockfs_syscall_unavailable
	stub sockfs, recvmsg, .Lsockfs_syscall_unavailable
	stub sockfs, send, .Lsockfs_syscall_unavailable
	stub sockfs, sendmsg, .Lsockfs_syscall_unavailable
	stub sockfs, sendto, .Lsockfs_syscall_unavailable
	stub sockfs, getpeername, .Lsockfs_syscall_unavailable
	stub sockfs, getsockname, .Lsockfs_syscall_unavailable
	stub sockfs, getsockopt, .Lsockfs_syscall_unavailable
	stub sockfs, setsockopt, .Lsockfs_syscall_unavailable
	stub sockfs, sockconfig, .Lsockfs_syscall_unavailable
	stub sockfs, sock_getmsg, nomod_zero
	stub sockfs, sock_putmsg, nomod_zero
	stub sockfs, snf_segmap, nomod_einval, LA_MODS_NOUNLOAD, 1
	stub sockfs, sock_getfasync, nomod_zero
	stub sockfs, socket_sendmblk, nomod_zero
	stub sockfs, socket_setsockopt, nomod_zero
	end_module sockfs

	module dcopy, misc
	stub dcopy, dcopy_alloc, nomod_minus_one
	stub dcopy, dcopy_free, nomod_minus_one
	stub dcopy, dcopy_cmd_alloc, nomod_minus_one
	stub dcopy, dcopy_cmd_free, nomod_void
	stub dcopy, dcopy_cmd_post, nomod_minus_one
	stub dcopy, dcopy_cmd_poll, nomod_minus_one
	end_module dcopy

	module ipsecah, drv
	stub ipsecah, sadb_acquire, nomod_zero, LA_MODS_WEAK
	stub ipsecah, ipsecah_algs_changed, nomod_zero, LA_MODS_WEAK
	stub ipsecah, sadb_alg_update, nomod_zero, LA_MODS_WEAK
	stub ipsecah, sadb_unlinkassoc, nomod_zero, LA_MODS_WEAK
	stub ipsecah, sadb_insertassoc, nomod_zero, LA_MODS_WEAK
	stub ipsecah, ipsecah_in_assocfailure, nomod_zero, LA_MODS_WEAK
	stub ipsecah, sadb_set_lpkt, nomod_zero, LA_MODS_WEAK
	stub ipsecah, ipsecah_icmp_error, nomod_zero, LA_MODS_WEAK
	end_module ipsecah

	module ipsecesp, drv
	stub ipsecesp, ipsecesp_algs_changed, nomod_zero, LA_MODS_WEAK
	stub ipsecesp, ipsecesp_in_assocfailure, nomod_zero, LA_MODS_WEAK
	stub ipsecesp, ipsecesp_icmp_error, nomod_zero, LA_MODS_WEAK
	end_module ipsecesp

	module keysock, drv
	stub keysock, keysock_plumb_ipsec, nomod_zero, LA_MODS_WEAK
	stub keysock, keysock_error, nomod_zero, LA_MODS_WEAK
	stub keysock, keysock_passup, nomod_zero, LA_MODS_WEAK
	end_module keysock

	module spdsock, drv
	stub spdsock, spdsock_update_pending_algs, nomod_zero, LA_MODS_WEAK
	end_module spdsock

	module procfs, fs
	stub procfs, prfree, nomod_zero
	stub procfs, prexit, nomod_zero
	stub procfs, prlwpfree, nomod_zero
	stub procfs, prlwpexit, nomod_zero
	stub procfs, prinvalidate, nomod_zero
	stub procfs, prnsegs, nomod_zero
	stub procfs, prgetcred, nomod_zero
	stub procfs, prgetpriv, nomod_zero
	stub procfs, prgetprivsize, nomod_zero
	stub procfs, prgetsecflags, nomod_zero
	stub procfs, prgetstatus, nomod_zero
	stub procfs, prgetlwpstatus, nomod_zero
	stub procfs, prgetpsinfo, nomod_zero
	stub procfs, prgetlwpsinfo, nomod_zero
	stub procfs, prnotify, nomod_zero
	stub procfs, prexecstart, nomod_zero
	stub procfs, prexecend, nomod_zero
	stub procfs, prrelvm, nomod_zero
	stub procfs, prbarrier, nomod_zero
	stub procfs, pr_getprot, nomod_zero
	stub procfs, pr_getprot_done, nomod_zero
	stub procfs, pr_getsegsize, nomod_zero
	stub procfs, pr_isobject, nomod_zero
	stub procfs, pr_isself, nomod_zero
	stub procfs, pr_allstopped, nomod_zero
	stub procfs, pr_free_watched_pages, nomod_zero
	stub procfs, prstop, nomod_zero
	stub procfs, prunstop, nomod_void
	stub procfs, prnostep, nomod_zero
	stub procfs, prstep, nomod_zero
	stub procfs, prhasx, nomod_zero
	stub procfs, prgetprxregsize, nomod_zero
	stub procfs, prgetprxregs, nomod_zero
	end_module procfs

	module dcfs, fs
	stub dcfs, decompvp, 0, 0
	end_module dcfs

	module FSS, sched
	stub FSS, fss_allocbuf, nomod_zero, LA_MODS_WEAK
	stub FSS, fss_freebuf, nomod_zero, LA_MODS_WEAK
	stub FSS, fss_changeproj, nomod_zero, LA_MODS_WEAK
	stub FSS, fss_changepset, nomod_zero, LA_MODS_WEAK
	end_module FSS

	module bootdev, misc
	stub bootdev, i_convert_boot_device_name, 0, 0
	end_module bootdev

	module sysacct, sys
	stub sysacct, acct, nomod_zero, LA_MODS_WEAK
	stub sysacct, acct_fs_in_use, nomod_zero, LA_MODS_WEAK
	end_module sysacct

	module semsys, sys
	stub semsys, semexit, nomod_zero, LA_MODS_WEAK
	end_module semsys

	module shmsys, sys
	stub shmsys, shmexit, nomod_zero, LA_MODS_WEAK
	stub shmsys, shmfork, nomod_zero, LA_MODS_WEAK
	stub shmsys, shmgetid, nomod_minus_one, LA_MODS_WEAK
	end_module shmsys

	module doorfs, sys
	stub doorfs, door_slam, nomod_zero, LA_MODS_WEAK
	stub doorfs, door_exit, nomod_zero, LA_MODS_WEAK
	stub doorfs, door_revoke_all, nomod_zero, LA_MODS_WEAK
	stub doorfs, door_fork, nomod_zero, LA_MODS_WEAK
	stub doorfs, door_ki_open, nomod_einval
	stub doorfs, door_ki_lookup, nomod_zero
	stub doorfs, door_ki_upcall, nomod_einval, LA_MODS_WEAK
	stub doorfs, door_ki_upcall_limited, nomod_einval, LA_MODS_WEAK
	stub doorfs, door_ki_hold, nomod_zero, LA_MODS_WEAK
	stub doorfs, door_ki_rele, nomod_zero, LA_MODS_WEAK
	stub doorfs, door_ki_info, nomod_einval, LA_MODS_WEAK
	end_module doorfs

	module idmap, misc
	stub idmap, kidmap_getgidbysid, nomod_zero, 0
	stub idmap, kidmap_getsidbygid, nomod_zero, 0
	stub idmap, kidmap_getsidbyuid, nomod_zero, 0
	stub idmap, kidmap_getuidbysid, nomod_zero, 0
	stub idmap, idmap_get_door, nomod_einval, 0
	stub idmap, idmap_unreg_dh, nomod_einval, 0
	stub idmap, idmap_reg_dh, nomod_einval, 0
	stub idmap, idmap_purge_cache, nomod_einval, 0
	end_module idmap

	module c2audit, sys
	stub c2audit, audit_init_module, nomod_zero
	stub c2audit, audit_start, nomod_zero
	stub c2audit, audit_finish, nomod_zero
	stub c2audit, audit, nomod_zero
	stub c2audit, auditdoor, nomod_zero
	stub c2audit, audit_closef, nomod_zero
	stub c2audit, audit_core_start, nomod_zero
	stub c2audit, audit_core_finish, nomod_zero
	stub c2audit, audit_strputmsg, nomod_zero
	stub c2audit, audit_savepath, nomod_zero
	stub c2audit, audit_anchorpath, nomod_zero
	stub c2audit, audit_exit, nomod_zero
	stub c2audit, audit_exec, nomod_zero
	stub c2audit, audit_spawn, nomod_zero
	stub c2audit, audit_symlink, nomod_zero
	stub c2audit, audit_symlink_create, nomod_zero
	stub c2audit, audit_vncreate_start, nomod_zero
	stub c2audit, audit_vncreate_finish, nomod_zero
	stub c2audit, audit_chdirec, nomod_zero
	stub c2audit, audit_setf, nomod_zero
	stub c2audit, audit_sock, nomod_zero
	stub c2audit, audit_fdsend, nomod_zero
	stub c2audit, audit_fdrecv, nomod_zero
	stub c2audit, audit_priv, nomod_zero
	stub c2audit, audit_setppriv, nomod_zero
	stub c2audit, audit_psecflags, nomod_zero
	stub c2audit, audit_devpolicy, nomod_zero
	stub c2audit, audit_setfsat_path, nomod_zero
	stub c2audit, au_doormsg, nomod_zero
	stub c2audit, au_uwrite, nomod_zero
	stub c2audit, au_to_arg32, nomod_zero
	stub c2audit, au_free_rec, nomod_zero
	end_module c2audit

	module cpr, misc
	stub cpr, cpr, 0, 0
	end_module cpr

	module cl_comm, misc
	stub cl_comm, cladmin, nomod_minus_one
	end_module cl_comm

	module kcf, misc
	stub kcf, random_get_blocking_bytes, nomod_minus_one
	stub kcf, random_get_bytes, nomod_minus_one
	stub kcf, random_get_pseudo_bytes, nomod_minus_one
	end_module kcf

	module dld, drv
	stub dld, dld_init_ops, nomod_void, 0
	stub dld, dld_fini_ops, nomod_void, 0
	stub dld, dld_devt_to_instance, nomod_minus_one, 0
	stub dld, dld_autopush, nomod_minus_one, 0
	stub dld, dld_getinfo, nomod_minus_one, 0
	end_module dld

	module dls, misc
	stub dls, dls_devnet_mac, nomod_zero, 0
	stub dls, dls_devnet_hold_tmp, nomod_einval, 0
	stub dls, dls_devnet_rele_tmp, nomod_void, 0
	stub dls, dls_devnet_hold_link, nomod_einval, 0
	stub dls, dls_devnet_rele_link, nomod_void, 0
	stub dls, dls_devnet_prop_task_wait, nomod_void, 0
	stub dls, dls_mgmt_get_linkid, nomod_einval, 0
	stub dls, dls_devnet_macname2linkid, nomod_einval, 0
	stub dls, dls_mgmt_get_linkinfo, nomod_einval, 0
	end_module dls

	module softmac, drv
	stub softmac, softmac_hold_device, nomod_einval, 0
	stub softmac, softmac_rele_device, nomod_void, 0
	stub softmac, softmac_recreate, nomod_void, 0
	end_module softmac

	module iptun, drv
	stub iptun, iptun_create, nomod_einval, 0
	stub iptun, iptun_delete, nomod_einval, 0
	end_module iptun

	module ipnet, drv
	stub ipnet, ipnet_if_getdev, nomod_zero, 0
	stub ipnet, ipnet_walk_if, nomod_zero, 0
	end_module ipnet
