/* Share the Windows host's UTF-8 conversion and exact argv quoting.
   These helpers are private to host.c, so compile it once in this unit. */
#include "../../platform/windows/host.c"

static wchar_t *sibling_path(const wchar_t *leaf) {
    wchar_t *path = malloc(COMMAND_CAP * sizeof(*path));
    if (!path)
        return NULL;
    DWORD n = GetModuleFileNameW(NULL, path, COMMAND_CAP);
    if (n && n < COMMAND_CAP) {
        while (n && path[n - 1] != L'\\' && path[n - 1] != L'/')
            --n;
        if (n && n + wcslen(leaf) < COMMAND_CAP) {
            wcscpy(path + n, leaf);
            return path;
        }
    }
    free(path);
    return NULL;
}

/* Editor pipes need both inheritable handles and STARTF_USESTDHANDLES.
   Duplicate the handles without changing the parent's inheritance flags. */
static BOOL inherit_stdio(STARTUPINFOW *si) {
    HANDLE self = GetCurrentProcess();
    si->cb = sizeof(*si);
    si->dwFlags = STARTF_USESTDHANDLES;
    return DuplicateHandle(self, GetStdHandle(STD_INPUT_HANDLE), self, &si->hStdInput,
                           0, TRUE, DUPLICATE_SAME_ACCESS) &&
           DuplicateHandle(self, GetStdHandle(STD_OUTPUT_HANDLE), self, &si->hStdOutput,
                           0, TRUE, DUPLICATE_SAME_ACCESS) &&
           DuplicateHandle(self, GetStdHandle(STD_ERROR_HANDLE), self, &si->hStdError,
                           0, TRUE, DUPLICATE_SAME_ACCESS);
}

/* Test children share a fresh log, never the caller's input or console. */
static BOOL test_stdio(STARTUPINFOW *si, const char *log) {
    SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
    wchar_t *path = wide(log, 1);
    if (!path) return FALSE;
    si->cb = sizeof(*si);
    si->dwFlags = STARTF_USESTDHANDLES;
    si->hStdOutput = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, &sa,
                                 CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    free(path);
    if (si->hStdOutput == INVALID_HANDLE_VALUE) return FALSE;
    si->hStdInput = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    HANDLE self = GetCurrentProcess();
    return si->hStdInput != INVALID_HANDLE_VALUE &&
           DuplicateHandle(self, si->hStdOutput, self, &si->hStdError,
                           0, TRUE, DUPLICATE_SAME_ACCESS);
}

int64_t tea_spawn(const char *const *argv, int64_t sibling, const char *cwd, const char *log) {
    if (!argv[0] || !argv[0][0] || strchr(argv[0], '"'))
        return -1;
    wchar_t *line = malloc(COMMAND_CAP * sizeof(*line));
    wchar_t *exe = wide(argv[0], 1);
    if (sibling && exe) {
        wchar_t *path = sibling_path(exe);
        free(exe);
        exe = path;
    }
    size_t used = 0;
    BOOL ok = line && exe && append_word(line, &used, exe);
    for (size_t i = 1; ok && argv[i]; ++i) {
        wchar_t *word = wide(argv[i], 0);
        ok = word && append_word(line, &used, word);
        free(word);
    }
    STARTUPINFOW si = {0};
    PROCESS_INFORMATION child;
    wchar_t *dir = *cwd ? wide(cwd, 1) : NULL;
    ok = ok && (!*cwd || dir) && (*log ? test_stdio(&si, log) : inherit_stdio(&si)) &&
         CreateProcessW(sibling || dir ? exe : NULL, line, NULL, NULL, TRUE, 0, NULL, dir, &si, &child);
    free(dir);
    free(line);
    free(exe);
    if (si.hStdInput && si.hStdInput != INVALID_HANDLE_VALUE) CloseHandle(si.hStdInput);
    if (si.hStdOutput && si.hStdOutput != INVALID_HANDLE_VALUE) CloseHandle(si.hStdOutput);
    if (si.hStdError) CloseHandle(si.hStdError);
    if (!ok)
        return -1;
    CloseHandle(child.hThread);
    DWORD status;
    /* The compiler has no timeout. Only the test runs with a private cwd. */
    DWORD waited = WaitForSingleObject(child.hProcess, *cwd ? 600000 : INFINITE);
    if (waited == WAIT_TIMEOUT && TerminateProcess(child.hProcess, 124))
        waited = WaitForSingleObject(child.hProcess, INFINITE);
    ok = waited == WAIT_OBJECT_0 && GetExitCodeProcess(child.hProcess, &status);
    CloseHandle(child.hProcess);
    return ok ? (int64_t)status : -1;
}

/* Preserve the spelling of ../ dependencies for the lock, but inspect
   every prefix before descending. Reject UNC, device and stream syntax.
   1 = file, 2 = directory, -2 = absent leaf, 0 = unsafe or unavailable. */
static int lock_kind(wchar_t *w) {
    if (!w || !*w) return 0;
    wchar_t *part = w;
    if (*part == L'\\') {
        if (part[1] == L'\\') return 0;
        ++part;
    } else if (part[1] == L':' && part[2] == L'\\' &&
               ((*part >= L'A' && *part <= L'Z') || (*part >= L'a' && *part <= L'z'))) {
        part += 3;
    }
    for (;;) {
        wchar_t *end = wcschr(part, L'\\');
        if (end) *end = 0;
        size_t n = wcslen(part);
        BOOL valid = n && !wcspbrk(part, L":<>|?*\"") && part[n - 1] != L' ' &&
                     (part[n - 1] != L'.' || !wcscmp(part, L".") || !wcscmp(part, L".."));
        DWORD attr = valid ? GetFileAttributesW(w) : INVALID_FILE_ATTRIBUTES;
        if (end) *end = L'\\';
        if (attr == INVALID_FILE_ATTRIBUTES)
            return valid && !end && GetLastError() == ERROR_FILE_NOT_FOUND ? -2 : 0;
        if (attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)) return 0;
        if (!end) return (attr & FILE_ATTRIBUTE_DIRECTORY) ? 2 : 1;
        if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) return 0;
        part = end + 1;
        while (*part == L'\\') ++part;
        if (!*part) return 2;
    }
}

int64_t tea_lock_kind(const char *path) {
    wchar_t *w = wide(path, 1);
    int kind = lock_kind(w);
    free(w);
    return kind;
}

/* Check the opened handle as well. Use a binary CRT descriptor so Coffee
   can consume arbitrary bytes including NUL, Ctrl-Z and CRLF. */
int64_t tea_lock_open(const char *path) {
    wchar_t *w = wide(path, 1);
    int kind = lock_kind(w);
    HANDLE h = kind == 1 ? CreateFileW(w, GENERIC_READ, FILE_SHARE_READ, NULL,
                                       OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL)
                         : INVALID_HANDLE_VALUE;
    free(w);
    if (h == INVALID_HANDLE_VALUE) return kind == -2 ? -2 : -1;
    BY_HANDLE_FILE_INFORMATION info;
    int fd = -1;
    if (GetFileType(h) == FILE_TYPE_DISK && GetFileInformationByHandle(h, &info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY |
                                   FILE_ATTRIBUTE_DEVICE)))
        fd = _open_osfhandle((intptr_t)h, _O_RDONLY | _O_BINARY | _O_NOINHERIT);
    if (fd < 0) CloseHandle(h);
    return fd;
}

int64_t tea_dir(const char *path, int64_t create) {
    wchar_t *w = wide(path, 1);
    if (!w) return 0;
    if (create && !CreateDirectoryW(w, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        free(w);
        return 0;
    }
    int kind = lock_kind(w);
    free(w);
    return kind == 2;
}

static BOOL directory_info(const char *path, BY_HANDLE_FILE_INFORMATION *info) {
    wchar_t *w = wide(path, 1);
    if (lock_kind(w) != 2) {
        free(w);
        return FALSE;
    }
    HANDLE h = CreateFileW(w, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    free(w);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    BOOL ok = GetFileInformationByHandle(h, info) && (info->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
              !(info->dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT);
    CloseHandle(h);
    return ok;
}

int64_t tea_same_dir(const char *left, const char *right) {
    BY_HANDLE_FILE_INFORMATION a, b;
    return directory_info(left, &a) && directory_info(right, &b) &&
           a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
           a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow;
}

/* Compare the current file with the input while excluding writers.
   Don't follow a link or split a hard-linked source or lock. */
static BOOL unchanged(HANDLE file, const char *before, int64_t size, BOOL replace) {
    BY_HANDLE_FILE_INFORMATION info;
    if (GetFileType(file) != FILE_TYPE_DISK || !GetFileInformationByHandle(file, &info) ||
        info.nFileSizeHigh || info.nFileSizeLow != size ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        (replace && (info.nNumberOfLinks != 1 || (info.dwFileAttributes & FILE_ATTRIBUTE_READONLY))))
        return FALSE;
    char buf[8192];
    while (size > 0) {
        DWORD got, n = size > (int64_t)sizeof(buf) ? sizeof(buf) : (DWORD)size;
        if (!ReadFile(file, buf, n, &got, NULL) || got != n || memcmp(buf, before, n))
            return FALSE;
        before += n;
        size -= n;
    }
    return TRUE;
}

int64_t tea_replace(const char *path, const char *before, int64_t size, const char *data, int64_t n) {
    wchar_t *w = wide(path, 1);
    if (!w) return 0;
    wchar_t *tmp = malloc((wcslen(w) + 32) * sizeof(*tmp));
    if (!tmp) {
        free(w);
        return 0;
    }
    swprintf(tmp, wcslen(w) + 32, L"%ls.tea-tmp-%lu", w, GetCurrentProcessId());
    HANDLE stage = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    BOOL ok = FALSE;
    if (stage != INVALID_HANDLE_VALUE) {
        DWORD wrote;
        ok = n >= 0 && n <= INT_MAX && WriteFile(stage, data, (DWORD)n, &wrote, NULL) && wrote == n;
        if (!CloseHandle(stage)) ok = FALSE;
        /* A missing lock (-1) must still be absent at publication. */
        if (ok && size >= 0) {
            HANDLE file = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                      NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
            ok = file != INVALID_HANDLE_VALUE && unchanged(file, before, size, TRUE);
            /* Some filesystems require a closed destination for replacement. */
            if (file != INVALID_HANDLE_VALUE && !CloseHandle(file)) ok = FALSE;
        }
        if (ok) ok = MoveFileExW(tmp, w, size < 0 ? 0 : MOVEFILE_REPLACE_EXISTING);
        if (!ok) DeleteFileW(tmp);
    }
    free(tmp);
    free(w);
    return ok;
}

/* Reserve all destinations exclusively before writing. Keeping the handles
   open lets rollback delete only files created by this invocation. */
int64_t tea_init(const char *src, const char *test, const char *manifest) {
    const wchar_t *dirs[] = {L"src", L"tests"};
    const wchar_t *paths[] = {L"src\\main.cf", L"tests\\test_main.cf", L"coffee.toml"};
    const char *data[] = {src, test, manifest};
    HANDLE files[3];
    BOOL created[2] = {FALSE, FALSE}, ok = FALSE;
    int count = 0;
    for (int i = 0; i < 2; ++i) {
        created[i] = CreateDirectoryW(dirs[i], NULL);
        if (!created[i]) {
            DWORD attr = GetFileAttributesW(dirs[i]);
            if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY) ||
                (attr & FILE_ATTRIBUTE_REPARSE_POINT))
                goto done;
        }
    }
    for (; count < 3; ++count) {
        files[count] = CreateFileW(paths[count], GENERIC_WRITE | DELETE, 0, NULL,
                                   CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (files[count] == INVALID_HANDLE_VALUE)
            goto done;
    }
    for (int i = 0; i < 3; ++i) {
        DWORD size = (DWORD)strlen(data[i]), wrote;
        if (!WriteFile(files[i], data[i], size, &wrote, NULL) || wrote != size)
            goto done;
    }
    ok = TRUE;
done:
    for (int i = 0; i < count; ++i) {
        if (!ok) {
            FILE_DISPOSITION_INFO discard = {TRUE};
            SetFileInformationByHandle(files[i], FileDispositionInfo, &discard, sizeof(discard));
        }
        CloseHandle(files[i]);
    }
    if (!ok)
        for (int i = 0; i < 2; ++i)
            if (created[i]) RemoveDirectoryW(dirs[i]);
    return ok;
}

/* One UTF-8 leaf per line. Never run a partial selection on enumeration
   or conversion failure. FindFirstFileW wildcards can match short aliases,
   so filter the actual long names. */
char *tea_names(const char *path, int64_t tests) {
    wchar_t *w = wide(path, 1);
    int kind = lock_kind(w);
    if (kind != 2) {
        free(w);
        return tests && kind == -2 ? calloc(1, 1) : NULL;
    }
    size_t size = wcslen(w) + 3;
    wchar_t *pattern = malloc(size * sizeof(*pattern));
    if (pattern) swprintf(pattern, size, L"%ls\\*", w);
    free(w);
    if (!pattern) return NULL;
    WIN32_FIND_DATAW entry;
    HANDLE it = FindFirstFileW(pattern, &entry);
    DWORD error = GetLastError();
    free(pattern);
    if (it == INVALID_HANDLE_VALUE)
        return error == ERROR_FILE_NOT_FOUND ? calloc(1, 1) : NULL;
    size_t used = 0, cap = 1024;
    char *names = malloc(cap);
    if (!names) goto fail;
    do {
        const wchar_t *name = entry.cFileName;
        const wchar_t *suffix = wcsrchr(name, L'.');
        if (!wcscmp(name, L".") || !wcscmp(name, L"..")) continue;
        if (tests && (*name == L'.' || !suffix || wcscmp(suffix, L".cf"))) continue;
        if (entry.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)) goto fail;
        if (tests && (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        for (const wchar_t *p = name; *p; ++p)
            if (*p < 32 || *p == 127) goto fail;
        char leaf[3 * MAX_PATH];
        int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name, -1,
                                    leaf, sizeof(leaf), NULL, NULL);
        if (!n) goto fail;
        if (used + n >= cap) {
            cap *= 2;
            char *more = realloc(names, cap);
            if (!more) goto fail;
            names = more;
        }
        memcpy(names + used, leaf, n);
        used += n;
        names[used - 1] = '\n';
    } while (FindNextFileW(it, &entry));
    if (GetLastError() != ERROR_NO_MORE_FILES) goto fail;
    FindClose(it);
    names[used] = 0;
    return names;
fail:
    FindClose(it);
    free(names);
    return NULL;
}

/* Check every prefix of a project-relative path, including the leaf.
   Reject drive/stream syntax, parent components and Win32 normalization.
   Return 0 on failure, 1 for an empty file and 2 for a nonempty file. */
int64_t tea_test_path(const char *path) {
    wchar_t *w = wide(path, 1);
    if (!w) return 0;
    int result = 0;
    for (wchar_t *part = w; ; ) {
        wchar_t *end = wcschr(part, L'\\');
        if (end) *end = 0;
        size_t len = wcslen(part);
        if (!len || wcspbrk(part, L":<>|?*\"") || part[len - 1] == L' ' ||
            (part[len - 1] == L'.' && wcscmp(part, L".")))
            break;
        WIN32_FILE_ATTRIBUTE_DATA info;
        if (!GetFileAttributesExW(w, GetFileExInfoStandard, &info) ||
            (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)))
            break;
        if (!end) {
            if (!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                result = (info.nFileSizeHigh || info.nFileSizeLow) ? 2 : 1;
            break;
        }
        if (!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) break;
        *end = L'\\';
        part = end + 1;
    }
    free(w);
    return result;
}

int64_t tea_same_name(const char *left, const char *right) {
    wchar_t *a = wide(left, 0), *b = wide(right, 0);
    int cmp = a && b ? CompareStringOrdinal(a, -1, b, -1, TRUE) : 0;
    free(a);
    free(b);
    return !cmp || cmp == CSTR_EQUAL;
}

/* Unlink stale regular outputs instead of truncating through aliases. */
int64_t tea_clear_result(const char *path) {
    wchar_t *w = wide(path, 1);
    if (!w) return 0;
    DWORD attr = GetFileAttributesW(w);
    BOOL ok = attr == INVALID_FILE_ATTRIBUTES ? GetLastError() == ERROR_FILE_NOT_FOUND :
              !(attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) && DeleteFileW(w);
    free(w);
    return ok;
}

/* Use this translation unit's strict UTF-8 conversion and lock path checks. */
#include "pack.c"

/* Update only uses ASCII leaves under the pinned working directory.
   Hold the exact original through commit or rollback, denying writers
   and deletes. Check delete access before moving either destination. */
int64_t tea_update_pin(const char *path, const char *before, int64_t size, int64_t replace) {
    DWORD access = GENERIC_READ | (replace ? DELETE : 0);
    wchar_t *w = wide(path, 1);
    HANDLE h = lock_kind(w) == 1 ? CreateFileW(w, access, FILE_SHARE_READ, NULL,
                                               OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL)
                                 : INVALID_HANDLE_VALUE;
    free(w);
    if (h == INVALID_HANDLE_VALUE) return -1;
    if (unchanged(h, before, size, replace != 0)) return (intptr_t)h;
    CloseHandle(h);
    return -1;
}

int64_t tea_update_close(int64_t handle, int64_t discard) {
    HANDLE h = (HANDLE)(intptr_t)handle;
    FILE_DISPOSITION_INFO remove = {TRUE};
    BOOL ok = !discard || SetFileInformationByHandle(h, FileDispositionInfo, &remove, sizeof(remove));
    return CloseHandle(h) && ok;
}

int64_t tea_update_stage(const char *path, const char *data, int64_t size) {
    wchar_t *w = wide(path, 1);
    if (!w) return -1;
    HANDLE h = CreateFileW(w, GENERIC_WRITE | DELETE, 0, NULL, CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    free(w);
    if (h == INVALID_HANDLE_VALUE) return -1;
    PackItem item = {NULL, data, size};
    if (pack_write(h, &item) && FlushFileBuffers(h)) return (intptr_t)h;
    tea_update_close((intptr_t)h, 1);
    return -1;
}

/* No replacement, even when restoring a backup. Never unlink by name. */
int64_t tea_update_move(int64_t handle, const char *dst) {
    wchar_t *w = pack_absolute(dst);
    BOOL ok = w && pack_rename((HANDLE)(intptr_t)handle, w);
    free(w);
    return ok;
}
