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

int64_t tea_spawn(const char *const *argv, int64_t sibling) {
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
    ok = ok && inherit_stdio(&si) &&
         CreateProcessW(sibling ? exe : NULL, line, NULL, NULL, TRUE, 0, NULL, NULL, &si, &child);
    free(line);
    free(exe);
    if (si.hStdInput) CloseHandle(si.hStdInput);
    if (si.hStdOutput) CloseHandle(si.hStdOutput);
    if (si.hStdError) CloseHandle(si.hStdError);
    if (!ok)
        return -1;
    CloseHandle(child.hThread);
    DWORD status;
    ok = WaitForSingleObject(child.hProcess, INFINITE) == WAIT_OBJECT_0 &&
         GetExitCodeProcess(child.hProcess, &status);
    CloseHandle(child.hProcess);
    return ok ? (int64_t)status : -1;
}

int64_t tea_dir(const char *path, int64_t create) {
    wchar_t *w = wide(path, 1);
    if (!w) return 0;
    if (create && !CreateDirectoryW(w, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        free(w);
        return 0;
    }
    DWORD attr = GetFileAttributesW(w);
    free(w);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) &&
           (!create || !(attr & FILE_ATTRIBUTE_REPARSE_POINT));
}

static BOOL directory_info(const char *path, BY_HANDLE_FILE_INFORMATION *info) {
    wchar_t *w = wide(path, 1);
    if (!w) return FALSE;
    HANDLE h = CreateFileW(w, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    free(w);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    BOOL ok = GetFileInformationByHandle(h, info) && (info->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    CloseHandle(h);
    return ok;
}

int64_t tea_same_dir(const char *left, const char *right) {
    BY_HANDLE_FILE_INFORMATION a, b;
    return directory_info(left, &a) && directory_info(right, &b) &&
           a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
           a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow;
}

/* Compare the current file with the formatter input while excluding
   writers. Don't follow a link or split a hard-linked source. */
static BOOL unchanged(HANDLE file, const char *before, int64_t size) {
    BY_HANDLE_FILE_INFORMATION info;
    if (GetFileType(file) != FILE_TYPE_DISK || !GetFileInformationByHandle(file, &info) ||
        info.nNumberOfLinks != 1 || info.nFileSizeHigh || info.nFileSizeLow != size ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_READONLY)))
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
    swprintf(tmp, wcslen(w) + 32, L"%ls.tea-fmt-%lu", w, GetCurrentProcessId());
    HANDLE stage = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    BOOL ok = FALSE;
    if (stage != INVALID_HANDLE_VALUE) {
        DWORD wrote;
        ok = n >= 0 && n <= INT_MAX && WriteFile(stage, data, (DWORD)n, &wrote, NULL) && wrote == n;
        if (!CloseHandle(stage)) ok = FALSE;
        HANDLE file = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                  NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
        ok = ok && file != INVALID_HANDLE_VALUE && unchanged(file, before, size);
        /* Replacing an open destination fails on some Windows filesystems
           even with FILE_SHARE_DELETE. Close it immediately before rename. */
        if (file != INVALID_HANDLE_VALUE && !CloseHandle(file)) ok = FALSE;
        if (ok) ok = MoveFileExW(tmp, w, MOVEFILE_REPLACE_EXISTING);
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
