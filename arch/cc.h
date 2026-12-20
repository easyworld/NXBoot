#include <sys/types.h>
#define SSIZE_MAX __LONG_MAX__
#define LWIP_NOASSERT 1
#define LWIP_PLATFORM_DIAG(x) do{}while(0)
unsigned int platform_rand(void);
#define LWIP_RAND() platform_rand()
