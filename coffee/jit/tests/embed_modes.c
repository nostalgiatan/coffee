/* Linux POSIX library. Usage: ./modes ./cfjit sample.cflib plugin.cflib ema1.cflib */
#define _POSIX_C_SOURCE 200809L
#include "cfjit.h"
#include <dirent.h>
#include <elf.h>
#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

_Static_assert(CFJIT_WORKER == 0 && CFJIT_SANDBOX == 1, "unexpected mode values");

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); _Exit(1); \
} } while (0)

struct module {
    void *data;
    int64_t size;
};

static const char *exe;
static struct module sample, plugin;
static const int64_t digits[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
static const int64_t untouched = INT64_C(0x123456789abcdef);

static struct module read_module(const char *path) {
    FILE *f = fopen(path, "rb");
    CHECK(f && fseek(f, 0, SEEK_END) == 0);
    long n = ftell(f);
    CHECK(n > 0 && fseek(f, 0, SEEK_SET) == 0);
    void *data = malloc((size_t)n);
    CHECK(data && fread(data, 1, (size_t)n, f) == (size_t)n);
    CHECK(fclose(f) == 0);
    return (struct module){data, n};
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
    return count;
}

/* Check only when no caller can still be waiting for its child. */
static void check_cleanup(int before) {
    pid_t pid;
    do { pid = waitpid(-1, NULL, WNOHANG); } while (pid < 0 && errno == EINTR);
    CHECK(pid == -1 && errno == ECHILD);
    CHECK(fd_count() == before);
}

static void expect(int line, int64_t status, bool is_void, int64_t mode, struct module mod,
                   const char *name, const int64_t *args, int64_t argc, int64_t ms,
                   int64_t mb, int64_t value) {
    enum { CAP = 128 };
    char err[CAP + 1];
    memset(err, '?', sizeof err);
    int64_t out = untouched;
    int64_t rc = cfjit_run(exe, mod.data, mod.size, name, args, argc, is_void ? NULL : &out,
                           mode, ms, mb, err, CAP);
    int64_t want = status || is_void ? untouched : value;
    if (rc != status || out != want || err[CAP] != '?' || !memchr(err, 0, CAP) ||
        (err[0] == 0) != (status == 0)) {
        fprintf(stderr, "FAIL line %d: mode %" PRId64 " %s, status %" PRId64
                " expected %" PRId64 ", out %" PRId64 " expected %" PRId64 ", err %.*s\n",
                line, mode, name ? name : "(null)", rc, status, out, want, CAP, err);
        _Exit(1);
    }
}

#define VALUE(...) expect(__LINE__, 0, false, __VA_ARGS__)
#define FAILS(status, ...) expect(__LINE__, status, false, __VA_ARGS__, 0)
#define VOID(status, ...) expect(__LINE__, status, true, __VA_ARGS__, 0)

static void check_mode(int64_t mode) {
    const int64_t lo[] = {INT64_MIN, 0}, hi[] = {0, INT64_MAX};
    const int64_t minus_one[] = {INT64_MIN, INT64_MAX}, minus_two[] = {-9, 7};
    int64_t heap = mode == CFJIT_SANDBOX ? 1 : 0;
    VALUE(mode, sample, "zero", NULL, 0, 0, 0, -INT64_C(9000000001));
    VALUE(mode, sample, "eight", digits, 8, INT32_MAX, mode == CFJIT_SANDBOX ? 4096 : 0, 12345678);
    VALUE(mode, sample, "two", lo, 2, 5000, heap, INT64_MIN);
    VALUE(mode, sample, "two", hi, 2, 5000, heap, INT64_MAX);
    VALUE(mode, sample, "two", minus_one, 2, 5000, heap, -1);
    VALUE(mode, sample, "two", minus_two, 2, 5000, heap, -2);
    VOID(0, mode, sample, "clear", NULL, 0, 5000, heap);

    /* Each fresh process starts with the plugin counter at zero. */
    VALUE(mode, plugin, "bump", digits, 1, 5000, 0, 1);
    VALUE(mode, plugin, "bump", digits + 1, 1, 5000, 0, 2);

    FAILS(-2, mode, sample, "absent", NULL, 0, 5000, 0);
    FAILS(-2, mode, sample, "two", digits, 1, 5000, 0);
    FAILS(-2, mode, sample, "clear", NULL, 0, 5000, 0);
    FAILS(-2, mode, plugin, "mixed", digits, 3, 5000, 0);
    FAILS(-2, mode, plugin, "narrow", NULL, 0, 5000, 0);
    VOID(-2, mode, sample, "zero", NULL, 0, 5000, 0);
    FAILS(-1, mode, sample, NULL, NULL, 0, 0, 0);
    FAILS(-1, mode, sample, "", NULL, 0, 0, 0);
    FAILS(-1, mode, sample, "two", NULL, 2, 0, 0);
    FAILS(-1, mode, sample, "zero", digits, -1, 0, 0);
    FAILS(-1, mode, sample, "eight", digits, 9, 0, 0);
    FAILS(-1, mode, sample, "zero", NULL, 0, -1, 0);
    FAILS(-1, mode, sample, "zero", NULL, 0, INT64_C(2147483648), 0);
    FAILS(-1, mode, sample, "zero", NULL, 0, 0, -1);
    struct module missing = {NULL, sample.size}, empty = {sample.data, 0}, bad = {"bad", 3};
    FAILS(-1, mode, missing, "zero", NULL, 0, 0, 0);
    FAILS(-1, mode, empty, "zero", NULL, 0, 0, 0);
    FAILS(-3, mode, bad, "zero", NULL, 0, 5000, 0);

    int64_t out = untouched;
    char short_err[9];
    memset(short_err, '?', sizeof short_err);
    CHECK(cfjit_run("/dev/null/cfjit", sample.data, sample.size, "zero", NULL, 0, &out,
                    mode, 5000, 0, short_err, 8) == -6);
    CHECK(out == untouched && short_err[8] == '?' && short_err[0] && memchr(short_err, 0, 8));
    char tiny[] = {'?', '!'};
    CHECK(cfjit_run(exe, sample.data, sample.size, "zero", NULL, 0, &out, mode,
                    -1, 0, tiny, 1) == -1);
    CHECK(out == untouched && tiny[0] == 0 && tiny[1] == '!');
    CHECK(cfjit_run(exe, sample.data, sample.size, "clear", NULL, 0, NULL, mode,
                    0, 0, NULL, 0) == 0);
}

/* noisy writes a fake worker result. Only the native call may print it. */
static void check_stdout(int64_t mode) {
    int fds[2];
    CHECK(fflush(stdout) == 0 && pipe(fds) == 0);
    int saved = dup(STDOUT_FILENO);
    CHECK(saved >= 0 && dup2(fds[1], STDOUT_FILENO) == STDOUT_FILENO);
    CHECK(close(fds[1]) == 0);
    VALUE(mode, plugin, "noisy", digits, 1, 5000, 0, 1);
    CHECK(dup2(saved, STDOUT_FILENO) == STDOUT_FILENO && close(saved) == 0);
    char buf[16];
    ssize_t n = read(fds[0], buf, sizeof buf);
    CHECK(close(fds[0]) == 0);
    if (mode == CFJIT_WORKER) {
        CHECK(n == 8 && memcmp(buf, "i64 999\n", 8) == 0);
    } else {
        CHECK(n == 0);
    }
}

static void worker_failures(void) {
    /* stop_child selects Linux syscall numbers by ELF machine. */
#if defined(__x86_64__)
    const int64_t machine = EM_X86_64;
#elif defined(__aarch64__)
    const int64_t machine = EM_AARCH64;
#elif defined(__riscv) && __riscv_xlen == 64
    const int64_t machine = EM_RISCV;
#else
#error Unsupported native cfjit architecture
#endif
    const int64_t zero = 0;
    FAILS(-4, CFJIT_WORKER, plugin, "quit", &zero, 1, 5000, 0);
    FAILS(-4, CFJIT_SANDBOX, plugin, "quit", &zero, 1, 5000, 0);
    FAILS(-5, CFJIT_WORKER, plugin, "stop_child", &machine, 1, 5000, 0);
    FAILS(-5, CFJIT_SANDBOX, sample, "big", NULL, 0, 5000, 1);
    VALUE(CFJIT_SANDBOX, sample, "big", NULL, 0, 5000, 8, 7);
}

static int64_t now_ns(void) {
    struct timespec ts;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

enum { THREADS = 4 };
static pthread_barrier_t barrier;

static void together(void) {
    int rc = pthread_barrier_wait(&barrier);
    CHECK(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

static void *caller(void *arg) {
    int64_t id = *(const int64_t *)arg;
    int64_t mode = id % 2 ? CFJIT_SANDBOX : CFJIT_WORKER;
    int64_t x = -INT64_C(5000000000) + id;
    together();
    if (id < 2) {
        int64_t start = now_ns();
        VOID(-7, mode, sample, "spin", NULL, 0, 150, 0);
        CHECK(now_ns() - start >= 150000000);
    } else {
        VALUE(mode, sample, "transform", &x, 1, 5000, 0, 8 * x + 28);
    }
    together();
    VALUE(mode, sample, "transform", &id, 1, 5000, 0, 8 * id + 28);
    return NULL;
}

static void concurrent_calls(void) {
    pthread_t threads[THREADS];
    int64_t ids[THREADS];
    CHECK(pthread_barrier_init(&barrier, NULL, THREADS) == 0);
    for (int i = 0; i < THREADS; ++i) {
        ids[i] = i;
        CHECK(pthread_create(&threads[i], NULL, caller, &ids[i]) == 0);
    }
    for (int i = 0; i < THREADS; ++i) CHECK(pthread_join(threads[i], NULL) == 0);
    CHECK(pthread_barrier_destroy(&barrier) == 0);
}

int main(int argc, char **argv) {
    CHECK(argc == 5);
    sigset_t alarms;
    CHECK(signal(SIGALRM, SIG_DFL) != SIG_ERR);
    CHECK(sigemptyset(&alarms) == 0 && sigaddset(&alarms, SIGALRM) == 0);
    CHECK(pthread_sigmask(SIG_UNBLOCK, &alarms, NULL) == 0);
    alarm(30);  /* Bound the test even if a deadline or barrier fails. */
    CHECK(prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0) == 0);
    exe = argv[1];
    sample = read_module(argv[2]);
    plugin = read_module(argv[3]);
    struct module importing = read_module(argv[4]);
    int before = fd_count();

    FAILS(-8, CFJIT_SANDBOX, importing, "compute", digits, 1, 5000, 0);
    free(importing.data);
    FAILS(-1, -1, sample, "zero", NULL, 0, 0, 0);
    FAILS(-1, 2, sample, "zero", NULL, 0, 0, 0);
    FAILS(-1, INT64_C(4294967296), sample, "zero", NULL, 0, 0, 0);
    FAILS(-1, CFJIT_WORKER, sample, "zero", NULL, 0, 0, 1);
    FAILS(-1, CFJIT_SANDBOX, sample, "zero", NULL, 0, 0, 4097);
    check_cleanup(before);
    for (int mode = CFJIT_WORKER; mode <= CFJIT_SANDBOX; ++mode) {
        check_mode(mode);
        check_stdout(mode);
        check_cleanup(before);
    }
    worker_failures();
    check_cleanup(before);
    concurrent_calls();
    check_cleanup(before);
    free(plugin.data);
    free(sample.data);
    alarm(0);
    puts("ok");
    return 0;
}
