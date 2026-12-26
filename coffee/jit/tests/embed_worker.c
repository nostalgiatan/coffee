/* Link with -pthread and libcfjit.a or libcfjit.so.
 * Usage: ./embed_worker ./cfjit plugin.cflib (from tests/isolated/plugin.cf). */
#define _POSIX_C_SOURCE 200809L
#include "cfjit.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); _Exit(1); \
} } while (0)

/* stop_child selects Linux syscall numbers by ELF machine. */
#if defined(__x86_64__)
enum { MACHINE = 62 };
#elif defined(__aarch64__)
enum { MACHINE = 183 };
#elif defined(__riscv) && __riscv_xlen == 64
enum { MACHINE = 243 };
#else
#error Unsupported native cfjit architecture
#endif

static const char *exe;
static void *artifact;
static int64_t size;
static const int64_t digits[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
static const int64_t untouched = INT64_C(0x123456789abcdef);

static void read_plugin(const char *path) {
    FILE *f = fopen(path, "rb");
    CHECK(f && fseek(f, 0, SEEK_END) == 0);
    size = ftell(f);
    CHECK(size > 0 && fseek(f, 0, SEEK_SET) == 0);
    artifact = malloc((size_t)size);
    CHECK(artifact && fread(artifact, 1, (size_t)size, f) == (size_t)size);
    CHECK(fclose(f) == 0);
}

static int fd_count(void) {
    DIR *dir = opendir("/proc/self/fd");
    CHECK(dir);
    int count = 0;
    struct dirent *entry;
    errno = 0;
    while ((entry = readdir(dir)) != NULL)
        if (entry->d_name[0] != '.') ++count;
    CHECK(errno == 0 && closedir(dir) == 0);
    return count;  /* Includes the directory itself on every scan. */
}

/* Only check between batches, never compete with a caller for its child. */
static void check_cleanup(int before) {
    pid_t pid;
    do { pid = waitpid(-1, NULL, WNOHANG); } while (pid < 0 && errno == EINTR);
    CHECK(pid == -1 && errno == ECHILD);  /* 0 means a live child, >0 a zombie. */
    CHECK(fd_count() == before);
}

enum { ERR_SIZE = 128 };
static void check_reply(int line, int64_t rc, int64_t expected, const char *err,
                        int64_t out, int64_t value) {
    if (rc != expected || out != value || !memchr(err, 0, ERR_SIZE) ||
        (rc == 0) != (err[0] == 0)) {
        fprintf(stderr, "FAIL line %d: status %" PRId64 " expected %" PRId64
                ", out %" PRId64 " expected %" PRId64 ", err %.*s\n",
                line, rc, expected, out, value, ERR_SIZE, err);
        _Exit(1);
    }
}

/* Each call owns its result and diagnostic, including during the races. */
#define I64(path, data, n, name, args, argc, ms, status, value) do { \
    char err_[ERR_SIZE]; memset(err_, '?', sizeof err_); \
    int64_t out_ = untouched; \
    int64_t rc_ = cfjit_run_i64v_worker(path, data, n, name, args, argc, &out_, \
                                        ms, err_, sizeof err_); \
    check_reply(__LINE__, rc_, status, err_, out_, value); \
} while (0)

#define VOID(name, args, argc, ms, status) do { \
    char err_[ERR_SIZE]; memset(err_, '?', sizeof err_); \
    int64_t rc_ = cfjit_run_void_worker(exe, artifact, size, name, args, argc, ms, \
                                        err_, sizeof err_); \
    check_reply(__LINE__, rc_, status, err_, 0, 0); \
} while (0)

static void bad_inputs(void) {
    I64(NULL, artifact, size, "zero", NULL, 0, 0, -1, untouched);
    I64("", artifact, size, "zero", NULL, 0, 0, -1, untouched);
    I64(exe, NULL, size, "zero", NULL, 0, 0, -1, untouched);
    I64(exe, artifact, 0, "zero", NULL, 0, 0, -1, untouched);
    I64(exe, artifact, -1, "zero", NULL, 0, 0, -1, untouched);
    I64(exe, artifact, size, NULL, NULL, 0, 0, -1, untouched);
    I64(exe, artifact, size, "", NULL, 0, 0, -1, untouched);
    I64(exe, artifact, size, "bump", NULL, 1, 0, -1, untouched);
    I64(exe, artifact, size, "zero", digits, -1, 0, -1, untouched);
    I64(exe, artifact, size, "eight", digits, 9, 0, -1, untouched);
    char tiny[2] = {'?', '!'};
    CHECK(cfjit_run_i64v_worker(exe, artifact, size, "zero", NULL, 0, NULL, 0, tiny, 1) == -1);
    CHECK(tiny[0] == 0 && tiny[1] == '!');
    I64(exe, artifact, size, "zero", NULL, 0, -1, -1, untouched);
    I64(exe, artifact, size, "zero", NULL, 0, INT64_C(2147483648), -1, untouched);
    VOID("clear", NULL, 0, -1, -1);
    VOID("clear", NULL, 0, INT64_C(2147483648), -1);
    I64(exe, artifact, size, "absent", NULL, 0, 0, -2, untouched);
    I64(exe, artifact, size, "clear", NULL, 0, 0, -2, untouched);
    VOID("zero", NULL, 0, 0, -2);
    I64(exe, "bad", 3, "zero", NULL, 0, 0, -3, untouched);
    I64("/dev/null/cfjit", artifact, size, "zero", NULL, 0, 0, -6, untouched);
}

static int64_t now_ms(void) {
    struct timespec ts;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* Leave a slot for the request memfd but none for pidfd_open. The two
 * close-on-exec descriptors keep the worker free to open its own files. */
static void no_pidfd_slot(int before) {
    struct rlimit saved;
    CHECK(getrlimit(RLIMIT_NOFILE, &saved) == 0);
    int a = open("/dev/null", O_RDONLY | O_CLOEXEC);
    int b = open("/dev/null", O_RDONLY | O_CLOEXEC);
    int slot = open("/dev/null", O_RDONLY | O_CLOEXEC);
    CHECK(a >= 0 && b >= 0 && slot >= 3);
    struct rlimit limited = saved;
    limited.rlim_cur = (rlim_t)slot + 1;
    CHECK(setrlimit(RLIMIT_NOFILE, &limited) == 0 && close(slot) == 0);
    VOID("clear", NULL, 0, 5000, 0);
    VOID("spin", NULL, 0, 50, -7);
    CHECK(setrlimit(RLIMIT_NOFILE, &saved) == 0);
    CHECK(close(a) == 0 && close(b) == 0);
    check_cleanup(before);
}

static atomic_int wait_done;
static volatile sig_atomic_t interrupted;
static void interrupt_wait(int sig) { interrupted = sig; }

/* A wait that restarts its full duration on EINTR will hit the watchdog. */
static void *interrupts(void *arg) {
    const struct timespec tick = {0, 10000000};
    while (!atomic_load(&wait_done)) {
        nanosleep(&tick, NULL);
        CHECK(pthread_kill(*(pthread_t *)arg, SIGUSR1) == 0);
    }
    return NULL;
}

static void failures_and_recovery(int before) {
    const int64_t zero = 0, machine = MACHINE;
    int64_t negative = -1;
    I64(exe, artifact, size, "may_panic", &negative, 1, 5000, -4, untouched);
    I64(exe, artifact, size, "quit", &zero, 1, 5000, -4, untouched);
    I64(exe, artifact, size, "stop_child", &machine, 1, 5000, -5, untouched);
    const int64_t wrong[] = {1, 2, 3, 4, 5, 0};
    VOID("check_six", wrong, 6, 5000, -4);
    check_cleanup(before);
    VOID("spin", NULL, 0, 1, -7);
    struct sigaction action = {.sa_handler = interrupt_wait}, previous;
    CHECK(sigemptyset(&action.sa_mask) == 0);
    CHECK(sigaction(SIGUSR1, &action, &previous) == 0);
    pthread_t waiter = pthread_self(), sender;
    CHECK(pthread_create(&sender, NULL, interrupts, &waiter) == 0);
    int64_t start = now_ms();
    VOID("spin", NULL, 0, 500, -7);
    int64_t elapsed = now_ms() - start;
    atomic_store(&wait_done, 1);
    CHECK(pthread_join(sender, NULL) == 0 && interrupted == SIGUSR1);
    CHECK(sigaction(SIGUSR1, &previous, NULL) == 0);
    CHECK(elapsed >= 500 && elapsed < 10000);
    check_cleanup(before);
    I64(exe, artifact, size, "zero", NULL, 0, 0, 0, -INT64_C(9000000001));
    VOID("clear", NULL, 0, INT32_MAX, 0);
    CHECK(cfjit_run_void_worker(exe, artifact, size, "clear", NULL, 0, 0, NULL, 0) == 0);
}

enum { THREADS = 4 };
static pthread_barrier_t start_calls;
static void together(void) {
    int rc = pthread_barrier_wait(&start_calls);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

static void *caller(void *arg) {
    int64_t id = *(const int64_t *)arg;
    together();
    I64(exe, artifact, size, "bump", &id, 1, 0, 0, id);
    together();
    if (id == 1) {
        VOID("spin", NULL, 0, 250, -7);
    } else if (id == 2) {
        I64(exe, artifact, size, "quit", &id, 1, 5000, -4, untouched);
    } else if (id == 3) {
        VOID("check_eight", digits, 8, 5000, 0);
    } else {
        I64(exe, artifact, size, "eight", digits, 8, 5000, 0, 12345678);
    }
    together();
    int64_t x = INT64_MIN + id;
    I64(exe, artifact, size, "bump", &x, 1, 5000, 0, x);
    return NULL;
}

static void concurrent_calls(void) {
    pthread_t threads[THREADS];
    int64_t ids[THREADS];
    CHECK(pthread_barrier_init(&start_calls, NULL, THREADS) == 0);
    for (int i = 0; i < THREADS; ++i) {
        ids[i] = i + 1;
        CHECK(pthread_create(&threads[i], NULL, caller, &ids[i]) == 0);
    }
    for (int i = 0; i < THREADS; ++i) CHECK(pthread_join(threads[i], NULL) == 0);
    CHECK(pthread_barrier_destroy(&start_calls) == 0);
}

int main(int argc, char **argv) {
    CHECK(argc == 3);
    sigset_t alarms;
    CHECK(signal(SIGALRM, SIG_DFL) != SIG_ERR);
    CHECK(sigemptyset(&alarms) == 0 && sigaddset(&alarms, SIGALRM) == 0);
    CHECK(sigaddset(&alarms, SIGUSR1) == 0);
    CHECK(pthread_sigmask(SIG_UNBLOCK, &alarms, NULL) == 0);
    alarm(60);  /* A broken deadline or thread deadlock must fail the test. */
    CHECK(prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0) == 0);
    exe = argv[1];
    read_plugin(argv[2]);
    int before = fd_count();
    const int64_t min = INT64_MIN, max = INT64_MAX;
    /* noisy prints a fake result to stdout. Only the worker reply counts. */
    I64(exe, artifact, size, "noisy", &min, 1, 0, 0, INT64_MIN);
    I64(exe, artifact, size, "bump", &max, 1, 5000, 0, INT64_MAX);
    VOID("check_eight", digits, 8, 0, 0);
    check_cleanup(before);
    bad_inputs();
    check_cleanup(before);
    failures_and_recovery(before);
    no_pidfd_slot(before);
    concurrent_calls();
    check_cleanup(before);
    I64(exe, artifact, size, "eight", digits, 8, 0, 0, 12345678);
    check_cleanup(before);
    free(artifact);
    alarm(0);
    puts("ok");
    return 0;
}
