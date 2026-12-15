#ifndef CF_WINDOWS_HOST_H
#define CF_WINDOWS_HOST_H

#include <stdint.h>

/* Borrowed for the process lifetime. UTF-8 without ASCII controls,
   including argv[0]. Each word ends in NUL, even empty words. Size excludes
   the extra final NUL. On failure the pointer and size are both zero. */
const char *cf_host_args(void);
int64_t cf_host_args_size(void);

/* Call before using stdin, stdout or stderr. Returns zero on success. */
int32_t cf_host_setup(void);

/* Cache identity uses the running executable, even when launched via PATH. */
int32_t cf_host_image(void *buffer, int64_t capacity);
int32_t cf_host_mkdir(const char *path);

/* NULL-terminated vector of UTF-8 strings. argv[0] names the executable.
   Wait for the child and return its exit code, or -1 on host failure. */
int32_t cf_host_run(const char *const *argv);

#endif
