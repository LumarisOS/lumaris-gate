#ifndef _SYS_SYNCH32_H
#define	_SYS_SYNCH32_H

#define	mutex_flag		flags.flag1
#define	mutex_ceiling		flags.ceiling
#define	mutex_type		flags.mbcp_type_un.mtype_rcount.count_type1
#define	mutex_rcount		flags.mbcp_type_un.mtype_rcount.count_type2
#define	mutex_magic		flags.magic
#define	mutex_owner		data
#define	mutex_lockword		lock.lock32.lockword
#define	mutex_lockword64	lock.owner64
#define	mutex_lockw		lock.lock64.pad[7]
#define	mutex_waiters		lock.lock64.pad[6]
#define	mutex_spinners		lock.lock64.pad[5]
#define	mutex_ownerpid		lock.lock32.ownerpid
#define	RECURSION_MAX		255

#define	cond_type		flags.type
#define	cond_magic		flags.magic
#define	cond_clockid		flags.flag[1]
#define	cond_waiters_user	flags.flag[2]
#define	cond_waiters_kernel	flags.flag[3]

#define	sema_count		count
#define	sema_type		type
#define	sema_waiters		flags[7]

#define	rwlock_readers		readers
#define	rwlock_type		type
#define	rwlock_magic		magic
#define	rwlock_owner		readercv.data
#define	rwlock_ownerpid		writercv.data
#define	URW_HAS_WAITERS		0x80000000
#define	URW_WRITE_LOCKED		0x40000000
#define	URW_READERS_MASK	0x3fffffff

#endif
