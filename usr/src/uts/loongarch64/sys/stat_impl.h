#ifndef _SYS_STAT_IMPL_H
#define	_SYS_STAT_IMPL_H

#include <sys/feature_tests.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

extern int fstat(int, struct stat *);
extern int stat(const char *_RESTRICT_KYWD, struct stat *_RESTRICT_KYWD);

#if !defined(__XOPEN_OR_POSIX) || defined(__EXTENSIONS__) || \
	defined(_ATFILE_SOURCE)
extern int fstatat(int, const char *, struct stat *, int);
#endif

#if !defined(__XOPEN_OR_POSIX) || defined(_XPG4_2) || defined(__EXTENSIONS__)
extern int lstat(const char *_RESTRICT_KYWD, struct stat *_RESTRICT_KYWD);
extern int mknod(const char *, mode_t, dev_t);
#endif

#ifdef __cplusplus
}
#endif

#endif
