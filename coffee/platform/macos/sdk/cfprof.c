#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <crt_externs.h>
#include <inttypes.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>

extern char **environ;

static int64_t micros(struct timeval t) {
    return (int64_t)t.tv_sec * 1000000 + t.tv_usec;
}

/* Like the Windows tool, measure one child and preserve its exit status.
 * Darwin reports ru_maxrss in bytes. There is no Linux ptrace dependency. */
int64_t profile_process(void) {
    int argc = *_NSGetArgc();
    char **argv = *_NSGetArgv();
    if (argc == 2 && !strcmp(argv[1], "--version")) {
        puts("cfprof " COFFEE_VERSION);
        return 0;
    }
    if (argc < 3 || strcmp(argv[1], "--") || !argv[2][0]) {
        puts("usage: cfprof -- program [args...]\n       cfprof --trace FILE [--json|--jit-json|--self-json|--events|--folded]");
        return argc == 2 && !strcmp(argv[1], "--help") ? 0 : 2;
    }
    pid_t pid;
    uint64_t start = clock_gettime_nsec_np(CLOCK_MONOTONIC);
    int err = posix_spawnp(&pid, argv[2], NULL, NULL, argv + 2, environ);
    if (err) {
        fprintf(stderr, "cfprof: %s: %s\n", argv[2], strerror(err));
        return 127;
    }
    struct rusage usage;
    int status;
    while (wait4(pid, &status, 0, &usage) < 0) {
        if (errno == EINTR) continue;
        perror("cfprof: wait4");
        return 1;
    }
    uint64_t elapsed = clock_gettime_nsec_np(CLOCK_MONOTONIC) - start;
    int code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    printf("cfprof: wall_us=%" PRIu64 " user_us=%" PRId64 " kernel_us=%" PRId64
           " peak_working_set_bytes=%ld exit=%d\n",
           elapsed / 1000, micros(usage.ru_utime), micros(usage.ru_stime), usage.ru_maxrss, code);
    return code;
}
