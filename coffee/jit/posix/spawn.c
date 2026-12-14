/* Linux descriptor transport only. The request and execution policy are Coffee. */
#define _GNU_SOURCE
#include <errno.h>
#include <spawn.h>
#include <stdint.h>
#include <sys/mman.h>
#include <unistd.h>

static int put_bytes(int fd, const char *p, int64_t n) {
    while (n > 0) {
        ssize_t done = write(fd, p, n);
        if (done < 0 && errno == EINTR) continue;
        if (done <= 0) return -1;
        p += done;
        n -= done;
    }
    return 0;
}

/* Each launch owns a fresh anonymous file. Only the requested child gets
 * this fd across exec, even when another host thread is spawning too. */
int64_t cfjit_posix_start(char *path, char *name, void *header, int64_t bytes,
                          void *data, int64_t n, int64_t *pid_out) {
    int fd = memfd_create("cfjit", MFD_CLOEXEC);
    if (fd == -1) return -1;
    posix_spawn_file_actions_t actions;
    if (put_bytes(fd, header, bytes) || put_bytes(fd, data, n) ||
        lseek(fd, 0, SEEK_SET) != 0 || posix_spawn_file_actions_init(&actions)) {
        close(fd);
        return -1;
    }
    pid_t pid;
    char *argv[] = {path, "--worker-fd", name, NULL};
    int rc = posix_spawn_file_actions_adddup2(&actions, fd, 3);
    if (!rc) rc = posix_spawn(&pid, path, &actions, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    if (rc) {
        close(fd);
        return -1;
    }
    *pid_out = pid;
    return fd;
}

int64_t cfjit_posix_finish(int64_t fd, int64_t at, void *reply) {
    ssize_t n;
    do { n = pread(fd, reply, 4096, at); } while (n < 0 && errno == EINTR);
    close(fd);
    return n;
}
