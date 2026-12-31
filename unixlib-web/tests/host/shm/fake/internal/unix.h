#include <errno.h>
#define __set_errno(e) (errno = (e), -1)
