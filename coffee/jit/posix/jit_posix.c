/* Private POSIX storage. The registry lock must work before cf_init runs. */
#include <pthread.h>

static pthread_mutex_t registry = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t codegen = PTHREAD_MUTEX_INITIALIZER;

void cfjit_registry_lock(void)   { pthread_mutex_lock(&registry); }
void cfjit_registry_unlock(void) { pthread_mutex_unlock(&registry); }
void cfjit_codegen_lock(void)    { pthread_mutex_lock(&codegen); }
void cfjit_codegen_unlock(void)  { pthread_mutex_unlock(&codegen); }
