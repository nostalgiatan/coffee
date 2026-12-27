#include "probe_clock.h"
#define clock_gettime probe_clock
#include "../kernels/host.c"
#undef clock_gettime
