#include <stdlib.h>
#include <unistd.h>

extern void _exithandle(void);

void
exit(int status)
{
	_exithandle();
	_exit(status);
}
