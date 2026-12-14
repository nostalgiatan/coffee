/* Link with host.c -Wl,--wrap,open,--wrap,read,--wrap,write,--wrap,access,--wrap,getcwd -lshell32
   and run without arguments in a writable directory. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../host.h"

/* Exercise the same linker symbols as Coffee even with MinGW access macros. */
#undef access

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "host.c:%d: %s failed (errno %d)\n", __LINE__, #expr, errno); \
        return 1; \
    } \
} while (0)

static int files(void) {
    char cwd[4096], tiny[1];
    CHECK(getcwd(cwd, sizeof(cwd)) == cwd);
    CHECK(strchr(cwd, '/') && !strchr(cwd, '\\'));
    CHECK(access(cwd, 0) == 0);
    CHECK(!getcwd(tiny, sizeof(tiny)) && errno == ERANGE);

    char path[80], alt[80];
    snprintf(path, sizeof(path), "./cf-host-%lu.bin", GetCurrentProcessId());
    strcpy(alt, path);
    alt[1] = '\\';
    CHECK(open(path, 1025) == -1);
    int fd = open(path, 193, 0600);
    CHECK(fd >= 0 && write(fd, "discard", 7) == 7 && close(fd) == 0);
    CHECK(access(alt, 4) == 0 && access(path, 1) == 0);
    CHECK(access(path, 8) == -1 && errno == EINVAL);
    CHECK(open(alt, 193, 0600) == -1 && errno == EEXIST);

    const unsigned char bytes[] = {'\n', 0, 0x1a, '\r', '\n', 0xff};
    fd = open(alt, 577, 0644);
    CHECK(fd >= 0 && write(fd, bytes, 3) == 3 && close(fd) == 0);
    fd = open(path, 1025);
    CHECK(fd >= 0 && write(fd, bytes + 3, 3) == 3 && close(fd) == 0);
    CHECK(open(path, 577 | 2048, 0644) == -1 && errno == EINVAL);
    CHECK(open(path, 3) == -1 && errno == EINVAL);
    unsigned char got[sizeof(bytes)];
    fd = open(path, 0);
    CHECK(fd >= 0 && read(fd, got, sizeof(got)) == (int)sizeof(got));
    CHECK(memcmp(got, bytes, sizeof(bytes)) == 0);
    CHECK(read(fd, got, 1) == 0 && close(fd) == 0);

    fd = open(path, 513);
    CHECK(fd >= 0 && close(fd) == 0);
    CHECK(_unlink(alt) == 0 && access(path, 0) == -1);
    CHECK(open(path, 513) == -1);
    fd = open(path, 1089, 0666);
    CHECK(fd >= 0 && close(fd) == 0 && _unlink(path) == 0);
    return 0;
}

static int packed_args(int argc, char **argv) {
    int64_t size = cf_host_args_size();
    const char *args = cf_host_args();
    CHECK(args && args == cf_host_args() && size > 0);
    int64_t at = 0;
    for (int i = 0; i < argc; ++i) {
        size_t n = strlen(argv[i]) + 1;
        CHECK((int64_t)n <= size - at && memcmp(args + at, argv[i], n) == 0);
        at += (int64_t)n;
    }
    CHECK(at == size && args[size - 1] == 0 && args[size] == 0);
    return 0;
}

int main(int argc, char **argv) {
    for (int fd = 0; fd < 3; ++fd)
        CHECK(_setmode(fd, _O_TEXT) != -1);
    CHECK(cf_host_setup() == 0);
    for (int fd = 0; fd < 3; ++fd)
        CHECK(_setmode(fd, _O_BINARY) == _O_BINARY);

    if (argc > 1 && !strcmp(argv[1], "--invalid")) {
        CHECK(!cf_host_args() && cf_host_args_size() == 0);
        return 23;
    }
    /* The CRT's narrow argv may use an ANSI code page. Only compare our
       UTF-8 buffer with the original bytes passed to CreateProcessW. */
    if (argc > 1 && !strcmp(argv[1], "--utf8")) {
        const char *packed = cf_host_args();
        CHECK(packed);
        const char *path = packed + strlen(packed) + 1 + sizeof("--utf8");
        CHECK(!strcmp(path, "\xe5\x92\x96\xe5\x95\xa1 \xf0\x9f\x98\x80"));
        CHECK(path + strlen(path) + 1 == packed + cf_host_args_size());
        return 29;
    }
    CHECK(packed_args(argc, argv) == 0);
    const char *roundtrip[] = {
        argv[0], "--child", "", "two words", "a\"b", "\\\"", "a\\\\\"b",
        "end in slash\\", "\\\\", "%PATH% & | ^", "a/b", "", NULL
    };
    if (argc > 1 && !strcmp(argv[1], "--child")) {
        CHECK(argc == (int)(sizeof(roundtrip) / sizeof(roundtrip[0])) - 1);
        for (int i = 1; i < argc; ++i)
            CHECK(!strcmp(argv[i], roundtrip[i]));
        return 37;
    }
    CHECK(files() == 0);
    CHECK(cf_host_run(roundtrip) == 37);
    CHECK(cf_host_run((const char *[]){argv[0], "--invalid", "a\nb", NULL}) == 23);
    CHECK(cf_host_run((const char *[]){argv[0], "--utf8", "\xe5\x92\x96\xe5\x95\xa1 \xf0\x9f\x98\x80", NULL}) == 29);
    CHECK(cf_host_run(NULL) == -1);
    CHECK(cf_host_run((const char *[]){"", NULL}) == -1);
    CHECK(cf_host_run((const char *[]){"bad\"name", NULL}) == -1);
    CHECK(cf_host_run((const char *[]){"./no such host executable.exe", NULL}) == -1);
    CHECK(cf_host_run((const char *[]){argv[0], "\xff", NULL}) == -1);
    static char too_long[32768];
    memset(too_long, 'x', sizeof(too_long) - 1);
    CHECK(cf_host_run((const char *[]){argv[0], too_long, NULL}) == -1);
    puts("cf_host ok");
    return 0;
}
