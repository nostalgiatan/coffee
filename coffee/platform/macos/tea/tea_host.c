// Darwin ABI boundary. Keep command construction and project logic in Tea.
#define _DARWIN_C_SOURCE 1
#include <crt_externs.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <mach-o/dyld.h>
#include <limits.h>

// Resolve a bundled executable relative to the running Tea image.
static int sibling_path(const char *name, char *out, size_t capacity) {
    char image[PATH_MAX], path[PATH_MAX];
    uint32_t n = sizeof image;
    if (strchr(name, '/') || _NSGetExecutablePath(image, &n) || !realpath(image, path))
        return -1;
    char *leaf = strrchr(path, '/');
    if (!leaf) return -1;
    leaf[1] = 0;
    int len = snprintf(out, capacity, "%s%s", path, name);
    return len < 0 || (size_t)len >= capacity || access(out, X_OK) ? -1 : 0;
}

const char *tea_arg(int64_t i) {
    return i >= 0 && i < *_NSGetArgc() ? (*_NSGetArgv())[i] : NULL;
}

int64_t tea_pid(void) { return getpid(); }

static int missing(void) { return errno == ENOENT ? -2 : -1; }

int64_t tea_anchor(int64_t dir, const char *name) {
    int fd = openat(dir == -100 ? AT_FDCWD : (int)dir, name,
                    O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    return fd < 0 ? missing() : fd;
}

int64_t tea_info(int64_t dir, const char *name, int64_t *data) {
    struct stat st;
    int rc = *name ? fstatat(dir, name, &st, AT_SYMLINK_NOFOLLOW) : fstat(dir, &st);
    if (rc < 0) return missing();
    if (data) {
        data[0] = st.st_mode & S_IFMT;
        data[1] = st.st_dev;
        data[2] = st.st_ino;
    }
    return 0;
}

int64_t tea_mkdir(int64_t dir, const char *name) { return mkdirat(dir, name, 0755); }
int64_t tea_stage(int64_t dir, const char *name) {
    return openat(dir, name, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
}
int64_t tea_publish(int64_t dir, const char *tmp, const char *name) {
    return renameatx_np(dir, tmp, dir, name, RENAME_EXCL);
}
int64_t tea_remove(int64_t dir, const char *name, int64_t directory) {
    return unlinkat(dir, name, directory ? AT_REMOVEDIR : 0);
}

static int open_regular(const char *path, int flags) {
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK | flags);
    if (fd < 0) return missing();
    struct stat st;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode)) return fd;
    close(fd);
    return -1;
}

// Translate Tea's flags here. Darwin arm64 has a distinct varargs ABI.
int64_t tea_open(const char *path, int64_t flags, void *mode) {
    if (flags == 0) return open_regular(path, 0);
    if (flags != 193 && flags != 577) return -1;
    return open(path, O_WRONLY | O_CREAT | O_NOFOLLOW | O_CLOEXEC |
                (flags == 193 ? O_EXCL : O_TRUNC), (mode_t)(uintptr_t)mode);
}

int64_t tea_dir(const char *path, int64_t create) {
    struct stat st;
    if (!create) return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
    if (mkdir(path, 0777) && errno != EEXIST) return 0;
    return lstat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

int64_t tea_same_dir(const char *left, const char *right) {
    struct stat a, b;
    return !stat(left, &a) && !stat(right, &b) && S_ISDIR(a.st_mode) &&
           a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}

// Reject ambiguous outputs even on a case-sensitive volume.
int64_t tea_same_name(const char *a, const char *b) { return !strcasecmp(a, b); }

int64_t tea_test_path(const char *path) {
    struct stat st;
    if (lstat(path, &st) || !S_ISREG(st.st_mode)) return 0;
    return st.st_size && !access(path, X_OK) ? 2 : 1;
}

int64_t tea_clear_result(const char *path) {
    struct stat st;
    if (lstat(path, &st)) return errno == ENOENT;
    return S_ISREG(st.st_mode) && !unlink(path);
}

int64_t tea_lock_kind(const char *path) {
    struct stat st;
    if (lstat(path, &st)) return missing();
    return S_ISDIR(st.st_mode) ? 2 : S_ISREG(st.st_mode) ? 1 : 0;
}

int64_t tea_lock_open(const char *path) {
    return open_regular(path, O_NOFOLLOW);
}

DIR *tea_entries(const char *path) {
    int fd = tea_anchor(-100, path);
    if (fd < 0) return NULL;
    DIR *dir = fdopendir(fd);
    if (!dir) close(fd);
    return dir;
}

const char *tea_next(DIR *dir) {
    errno = 0;
    struct dirent *entry = readdir(dir);
    if (!entry) return errno ? NULL : "";
    return entry->d_name;
}

void tea_end(DIR *dir) { closedir(dir); }

int64_t tea_input(const char *path) {
    struct stat st;
    if (stat(path, &st)) return -1;
    return S_ISREG(st.st_mode) ? 1 : 0;
}

// Match the previously read bytes and preserve ordinary permission bits.
static int unchanged(const char *path, const char *before, int64_t size, mode_t *mode) {
    int fd = tea_lock_open(path);
    if (fd < 0) return 0;
    struct stat st;
    int ok = !fstat(fd, &st) && st.st_size == size && st.st_nlink == 1 &&
             !(st.st_mode & 07000);
    if (ok) *mode = st.st_mode & 0777;
    char buf[8192];
    while (ok && size > 0) {
        ssize_t got = read(fd, buf, sizeof buf);
        if (got <= 0 || got > size || memcmp(buf, before, got)) { ok = 0; break; }
        before += got;
        size -= got;
    }
    return !close(fd) && ok;
}

int64_t tea_replace(const char *path, const char *before, int64_t size,
                    const char *data, int64_t n) {
    char *tmp = NULL;
    if (asprintf(&tmp, "%s.tea.XXXXXX", path) < 0) return 0;
    int fd = mkstemp(tmp);
    if (fd < 0) { free(tmp); return 0; }
    while (n > 0) {
        ssize_t written = write(fd, data, n);
        if (written <= 0) break;
        data += written;
        n -= written;
    }
    mode_t mode = 0644;
    int ok = !n && (size < 0 || unchanged(path, before, size, &mode)) && !fchmod(fd, mode);
    if (close(fd) || !ok || (size < 0 ? tea_publish(AT_FDCWD, tmp, path) : rename(tmp, path))) {
        unlink(tmp);
        ok = 0;
    }
    free(tmp);
    return ok;
}

// Only the test executable has a timeout. Keep its PID reserved until
// the process group has been terminated, then reap the direct child.
static int collect(pid_t pid, int timed) {
    int status;
    struct timespec start, now, pause = {0, 10000000};
    if (timed && clock_gettime(CLOCK_MONOTONIC, &start)) goto cancel;
    for (;;) {
        pid_t done = waitpid(pid, &status, timed ? WNOHANG : 0);
        if (done == pid) {
            if (WIFEXITED(status)) return WEXITSTATUS(status);
            return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 125;
        }
        if (done < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (clock_gettime(CLOCK_MONOTONIC, &now) || now.tv_sec - start.tv_sec >= 600)
            break;
        nanosleep(&pause, NULL);
    }
cancel:
    kill(pid, SIGKILL);
    kill(-pid, SIGKILL);
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return 124;
}

int64_t tea_spawn(char *const *argv, int64_t sibling, const char *cwd, const char *log) {
    char helper[PATH_MAX];
    if (!argv[0] || !*argv[0]) return -1;
    if (sibling && sibling_path(argv[0], helper, sizeof helper)) return -1;
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid) return collect(pid, *cwd != 0);
    if (*log) {
        int in = open("/dev/null", O_RDONLY);
        int out = open(log, O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (in < 0 || out < 0 || dup2(in, 0) < 0 || dup2(out, 1) < 0 || dup2(out, 2) < 0)
            _exit(125);
        if (in > 2) close(in);
        if (out > 2) close(out);
    }
    if (*cwd && (setpgid(0, 0) || chdir(cwd))) _exit(125);
    if (sibling) execv(helper, argv);
    else execvp(argv[0], argv);
    _exit(127);
}
