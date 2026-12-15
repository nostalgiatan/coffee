#define _DARWIN_C_SOURCE 1
#include <crt_externs.h>
#include <mach-o/dyld.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

const char *mac_arg(int64_t index) {
    return index >= 0 && index < *_NSGetArgc() ? (*_NSGetArgv())[index] : NULL;
}

int64_t mac_image(void *buffer, int64_t capacity) {
    if (capacity < 1 || capacity > UINT32_MAX) return -1;
    uint32_t n = (uint32_t)capacity;
    return _NSGetExecutablePath(buffer, &n);
}

// Translate the compiler's three supported open modes at the boundary.
int64_t mac_open(const char *path, int64_t flags, void *mode) {
    if (flags == 0) return open(path, O_RDONLY);
    if (flags == 1) return open(path, O_WRONLY);
    if (flags == 577) return open(path, O_WRONLY | O_CREAT | O_TRUNC, (mode_t)(uintptr_t)mode);
    return -1;
}

// LSP workspace traversal. Darwin arm64 requires a fixed-signature bridge
// to openat, just as mac_open does for open. Never create a workspace file.
int64_t mac_lsp_openat(int64_t parent, const char *name, int64_t directory) {
    int flags = O_RDONLY | O_NOFOLLOW | O_CLOEXEC | (directory ? O_DIRECTORY : O_NONBLOCK);
    return openat(parent < 0 ? AT_FDCWD : (int)parent, name, flags);
}

int64_t mac_source(const char *path) {
    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return -1;
    struct stat st;
    if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode)) return fd;
    close(fd);
    return -1;
}

// The Coffee inbox uses bit 0 for stdin and bit 1 for the report.
// Include EOF and errors so the owning reader can close the stream.
int64_t mac_poll(int64_t worker) {
    struct pollfd fds[] = {{STDIN_FILENO, POLLIN, 0}, {(int)worker, POLLIN, 0}};
    int rc;
    do {
        rc = poll(fds, worker < 0 ? 1 : 2, worker < 0 ? 0 : -1);
    } while (rc < 0 && errno == EINTR);
    if (rc < 0) return -1;
    return (fds[0].revents ? 1 : 0) | (fds[1].revents ? 2 : 0);
}

// Both macOS targets store two 32-bit descriptors in one LE word.
int64_t mac_pipe(int *pair) { return pipe(pair); }
int64_t mac_redirect(int64_t fd) { return dup2((int)fd, STDOUT_FILENO); }
int64_t mac_cancel(int64_t pid) { return pid > 0 ? kill((pid_t)pid, SIGKILL) : -1; }

int64_t mac_wait(int64_t pid, int *status) {
    pid_t result;
    do {
        result = waitpid((pid_t)pid, status, 0);
    } while (result < 0 && errno == EINTR);
    return result;
}

int64_t mac_arm(void) {
#ifdef __aarch64__
    return 1;
#else
    return 0;
#endif
}

// Leave no named intermediate on success or failure. Pass paths to cc
// as individual arguments, including output names with spaces.
int64_t mac_link(const unsigned char *data, int64_t count, const char *output) {
    if (!output || !*output || count <= 0) return 1;
    char *path = NULL;
    if (asprintf(&path, "%s.XXXXXXXX.o", output) < 0) return 1;
    int fd = mkstemps(path, 2);
    if (fd < 0) { perror("coffee2: temporary object"); free(path); return 1; }
    int result = 1;
    while (count > 0) {
        ssize_t n = write(fd, data, (size_t)count);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        data += n;
        count -= n;
    }
    if (close(fd) == 0 && count == 0) {
        char *argv[] = {"cc", "-Wl,-stack_size,0x2000000", "-o", (char *)output, "--", path, NULL};
        pid_t child;
        int rc = posix_spawn(&child, "/usr/bin/cc", NULL, NULL, argv, *_NSGetEnviron());
        if (rc == 0) {
            int status;
            if (mac_wait(child, &status) == child && WIFEXITED(status))
                result = WEXITSTATUS(status);
        } else {
            fprintf(stderr, "coffee2: cc failed to start (%s)\n", strerror(rc));
        }
    }
    if (unlink(path) < 0) {
        perror("coffee2: removing temporary object");
        result = 1;
    }
    free(path);
    return result;
}
