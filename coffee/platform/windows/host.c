#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <direct.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <limits.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <wchar.h>
#include "host.h"

/* CreateProcessW counts the terminating NUL. Keep a separate sentinel
   after the packed words so an empty final argument remains observable. */
enum { COMMAND_CAP = 32767, ARGS_CAP = 3 * COMMAND_CAP };
static INIT_ONCE args_once = INIT_ONCE_STATIC_INIT;
static char args[ARGS_CAP + 1];
static int64_t args_size;

static BOOL CALLBACK load_args(PINIT_ONCE once, void *param, void **context) {
    (void)once;
    (void)param;
    (void)context;
    int argc;
    wchar_t **words = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!words)
        return FALSE;
    size_t n = 0;
    for (int i = 0; i < argc; ++i) {
        /* The driver separates paths on LF. Preserve all UTF-8 bytes
           but reject control characters that would split a word. */
        for (const wchar_t *s = words[i]; *s; ++s) {
            if (*s < 32 || *s == 127) {
                LocalFree(words);
                return FALSE;
            }
        }
        int len = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
            words[i], -1, args + n, (int)(ARGS_CAP - n), NULL, NULL);
        if (!len || n + len > ARGS_CAP) {
            LocalFree(words);
            return FALSE;
        }
        n += len;
    }
    LocalFree(words);
    args[n] = 0;
    args_size = (int64_t)n;
    return TRUE;
}

const char *cf_host_args(void) {
    return InitOnceExecuteOnce(&args_once, load_args, NULL, NULL) ? args : NULL;
}

int64_t cf_host_args_size(void) {
    return cf_host_args() ? args_size : 0;
}

int32_t cf_host_setup(void) {
    for (int fd = 0; fd <= 2; ++fd)
        if (_setmode(fd, _O_BINARY) == -1)
            return -1;
    return 0;
}

static wchar_t *wide(const char *s, int path) {
    if (!s) {
        errno = EINVAL;
        return NULL;
    }
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, NULL, 0);
    if (!n) {
        errno = EILSEQ;
        return NULL;
    }
    wchar_t *w = malloc((size_t)n * sizeof(*w));
    if (!w)
        return NULL;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, w, n)) {
        free(w);
        errno = EILSEQ;
        return NULL;
    }
    if (path)
        for (int i = 0; i < n; ++i)
            if (w[i] == L'/')
                w[i] = L'\\';
    return w;
}

int32_t cf_host_image(void *buffer, int64_t capacity) {
    wchar_t path[COMMAND_CAP + 1];
    DWORD n = GetModuleFileNameW(NULL, path, COMMAND_CAP + 1);
    if (!n || n > COMMAND_CAP || capacity < 1 || capacity > INT_MAX)
        return -1;
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path, -1,
        (char *)buffer, (int)capacity, NULL, NULL) ? 0 : -1;
}

int32_t cf_host_mkdir(const char *path) {
    wchar_t *w = wide(path, 1);
    if (!w)
        return -1;
    int done = CreateDirectoryW(w, NULL);
    if (!done && GetLastError() == ERROR_ALREADY_EXISTS) {
        DWORD attrs = GetFileAttributesW(w);
        done = attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY);
    }
    free(w);
    return done ? 0 : -1;
}

/* Only the Linux bits used for ordinary files. In particular Linux
   O_EXCL and O_TRUNC have different meanings in the Windows CRT. */
int __wrap_open(const char *path, int flags, ...) {
    enum { CREATE = 64, EXCLUSIVE = 128, TRUNCATE = 512, APPEND = 1024 };
    int access = flags & 3;
    if ((flags & ~(3 | CREATE | EXCLUSIVE | TRUNCATE | APPEND)) ||
        access == 3 || (!access && (flags & (TRUNCATE | APPEND))) ||
        ((flags & EXCLUSIVE) && !(flags & CREATE))) {
        errno = EINVAL;
        return -1;
    }
    int options = _O_BINARY | _O_NOINHERIT;
    options |= access == 2 ? _O_RDWR : access == 1 ? _O_WRONLY : _O_RDONLY;
    if (flags & EXCLUSIVE) options |= _O_EXCL;
    if (flags & TRUNCATE) options |= _O_TRUNC;
    if (flags & APPEND) options |= _O_APPEND;
    int mode = 0;
    if (flags & CREATE) {
        options |= _O_CREAT;
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, int) & (_S_IREAD | _S_IWRITE);
        va_end(ap);
    }
    wchar_t *w = wide(path, 1);
    if (!w)
        return -1;
    int fd = _wopen(w, options, mode);
    free(w);
    return fd;
}

/* Coffee passes a machine-word count. The CRT takes unsigned int and
   reports the transferred byte count through a signed int. */
int __wrap_read(int fd, void *buf, size_t count) {
    if (count > INT_MAX) {
        errno = EINVAL;
        return -1;
    }
    return _read(fd, buf, (unsigned int)count);
}

int __wrap_write(int fd, const void *buf, size_t count) {
    if (count > INT_MAX) {
        errno = EINVAL;
        return -1;
    }
    return _write(fd, buf, (unsigned int)count);
}

int __wrap_access(const char *path, int mode) {
    if (mode & ~7) {
        errno = EINVAL;
        return -1;
    }
    wchar_t *w = wide(path, 1);
    if (!w)
        return -1;
    /* No CRT execute bit. X_OK alone checks existence. */
    int rc = _waccess(w, mode & 6);
    free(w);
    return rc;
}

char *__wrap_getcwd(char *buf, size_t size) {
    wchar_t *w = _wgetcwd(NULL, 0);
    if (!w)
        return NULL;
    for (wchar_t *p = w; *p; ++p)
        if (*p == L'\\')
            *p = L'/';
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, -1, NULL, 0, NULL, NULL);
    if (!n || ((buf || size) && (size_t)n > size)) {
        free(w);
        errno = n ? ERANGE : EILSEQ;
        return NULL;
    }
    char *out = buf ? buf : malloc(size ? size : (size_t)n);
    if (out && !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, -1, out, n, NULL, NULL)) {
        if (!buf)
            free(out);
        out = NULL;
        errno = EILSEQ;
    }
    free(w);
    return out;
}

/* Always quote, including empty words. Double a run of backslashes
   before a closing or embedded quote, then escape an embedded quote. */
static int append_word(wchar_t *line, size_t *used, const wchar_t *s) {
    size_t n = *used;
    if (n + 3 >= COMMAND_CAP)
        return 0;
    if (n)
        line[n++] = L' ';
    line[n++] = L'"';
    for (;;) {
        size_t slashes = 0;
        while (*s == L'\\') {
            ++slashes;
            ++s;
        }
        if (!*s || *s == L'"')
            slashes = 2 * slashes + (*s == L'"');
        if (n + slashes + 1 >= COMMAND_CAP)
            return 0;
        for (size_t i = 0; i < slashes; ++i)
            line[n++] = L'\\';
        if (!*s)
            break;
        line[n++] = *s++;
    }
    line[n++] = L'"';
    line[n] = 0;
    *used = n;
    return 1;
}

int32_t cf_host_run(const char *const *argv) {
    if (!argv || !argv[0] || !argv[0][0] || strchr(argv[0], '"'))
        return -1;
    wchar_t *line = malloc(COMMAND_CAP * sizeof(*line));
    if (!line)
        return -1;
    size_t used = 0;
    for (size_t i = 0; argv[i]; ++i) {
        wchar_t *word = wide(argv[i], i == 0);
        int ok = word && append_word(line, &used, word);
        free(word);
        if (!ok) {
            free(line);
            return -1;
        }
    }
    STARTUPINFOW startup = {0};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child;
    BOOL started = CreateProcessW(NULL, line, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &child);
    free(line);
    if (!started)
        return -1;
    CloseHandle(child.hThread);
    DWORD code;
    BOOL ok = WaitForSingleObject(child.hProcess, INFINITE) == WAIT_OBJECT_0 &&
              GetExitCodeProcess(child.hProcess, &code);
    CloseHandle(child.hProcess);
    return ok ? (int32_t)code : -1;
}
