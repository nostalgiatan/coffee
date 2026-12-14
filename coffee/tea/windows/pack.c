#include <stdio.h>

/* Included by tea.c. Only filesystem operations live here. The Coffee
   codec validates the complete archive before passing any output entries. */
static BOOL pack_component(const wchar_t *name) {
    size_t n = wcslen(name);
    if (!n || n > 255 || name[n - 1] == L' ' || name[n - 1] == L'.' ||
        wcspbrk(name, L":/\\<>|?*\"")) return FALSE;
    for (size_t i = 0; i < n; ++i)
        if (name[i] < 32 || name[i] > 126) return FALSE;
    /* DOS devices also match before the first extension, after removing
       spaces at the end of the stem. Non-ASCII superscripts are excluded. */
    size_t len = wcscspn(name, L".");
    while (len && name[len - 1] == L' ') --len;
    const wchar_t *devices[] = {L"CON", L"PRN", L"NUL", L"AUX", L"CONIN$", L"CONOUT$", L"CLOCK$"};
    for (size_t i = 0; i < sizeof(devices) / sizeof(*devices); ++i)
        if (len == wcslen(devices[i]) && !_wcsnicmp(name, devices[i], len)) return FALSE;
    return !(len == 4 && name[3] >= L'0' && name[3] <= L'9' &&
             (!_wcsnicmp(name, L"COM", 3) || !_wcsnicmp(name, L"LPT", 3)));
}

int64_t tea_pack_member(const char *path) {
    wchar_t *w = wide(path, 1);
    if (!w) return 0;
    BOOL ok = TRUE;
    for (wchar_t *part = w; ok; ) {
        wchar_t *sep = wcschr(part, L'\\');
        if (sep) *sep = 0;
        ok = pack_component(part) && _wcsicmp(part, L".git") && _wcsicmp(part, L"target");
        if (!sep) break;
        part = sep + 1;
    }
    free(w);
    return ok;
}

/* Reject both short-name aliases and wrong-case lookups. Check the opened
   object separately, even when FindFirstFile reported a normal directory. */
static int pack_exact(const wchar_t *path, const wchar_t *name) {
    WIN32_FIND_DATAW info;
    HANDLE it = FindFirstFileW(path, &info);
    if (it == INVALID_HANDLE_VALUE) return 0;
    FindClose(it);
    if (wcscmp(name, info.cFileName) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DEVICE | FILE_ATTRIBUTE_REPARSE_POINT))) return 0;
    return (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 2 : 1;
}

int64_t tea_pack_kind(const char *path) {
    wchar_t *w = wide(path, 1);
    if (!w) return 0;
    wchar_t *sep = wcsrchr(w, L'\\');
    const wchar_t *name = sep ? sep + 1 : w;
    int kind = pack_component(name) ? pack_exact(w, name) : 0;
    free(w);
    return kind;
}

int64_t tea_pack_size(int64_t fd) {
    return _filelengthi64((int)fd);
}

typedef struct {
    char *path;
    size_t count;
    HANDLE pins[];
} PackDir;

const char *tea_pack_path(int64_t dir) {
    return ((PackDir *)(intptr_t)dir)->path;
}

void tea_pack_close(int64_t dir) {
    PackDir *d = (PackDir *)(intptr_t)dir;
    if (!d) return;
    while (d->count) CloseHandle(d->pins[--d->count]);
    free(d->path);
    free(d);
}

static HANDLE pack_pin(const wchar_t *path, DWORD access) {
    HANDLE h = CreateFileW(path, FILE_READ_ATTRIBUTES | access, FILE_SHARE_READ,
                           NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    BY_HANDLE_FILE_INFORMATION info;
    if (h != INVALID_HANDLE_VALUE &&
        (!GetFileInformationByHandle(h, &info) || !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
         (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)))) {
        CloseHandle(h);
        return INVALID_HANDLE_VALUE;
    }
    return h;
}

/* Pin every prefix without delete sharing, before allowing ".." to consume
   it. Parent navigation is only for explicit local paths, never members. */
int64_t tea_pack_dir(const char *path) {
    size_t n = strlen(path);
    if (!n || n >= 4096) return -1;
    wchar_t *w = wide(path, 1);
    if (!w) return -1;
    PackDir *d = calloc(1, sizeof(*d) + (n + 1) * sizeof(HANDLE));
    if (!d) {
        free(w);
        return -1;
    }
    d->path = _strdup(path);
    if (!d->path) goto fail;
    wchar_t *part = w;
    if (*part == L'\\') {
        if (part[1] == L'\\') goto fail;
        ++part;
    } else if (part[1] == L':') {
        if (part[2] != L'\\' || !((*part >= L'a' && *part <= L'z') ||
                                   (*part >= L'A' && *part <= L'Z'))) goto fail;
        part += 3;
    }
    for (;;) {
        wchar_t *sep = wcschr(part, L'\\');
        if (sep) *sep = 0;
        if (*part && wcscmp(part, L".") && wcscmp(part, L"..") &&
            (!pack_component(part) || pack_exact(w, part) != 2)) goto fail;
        HANDLE h = pack_pin(w, 0);
        if (h == INVALID_HANDLE_VALUE) goto fail;
        d->pins[d->count++] = h;
        if (!sep) break;
        *sep = L'\\';
        part = sep + 1;
        while (*part == L'\\') ++part;
        if (!*part) break;
    }
    free(w);
    return (intptr_t)d;
fail:
    free(w);
    tea_pack_close((intptr_t)d);
    return -1;
}

static wchar_t *pack_absolute(const char *path) {
    wchar_t *w = wide(path, 1);
    if (!w) return NULL;
    wchar_t *full = malloc(COMMAND_CAP * sizeof(*full));
    DWORD n = full ? GetFullPathNameW(w, COMMAND_CAP, full, NULL) : 0;
    free(w);
    if (n < 3 || n >= COMMAND_CAP || full[1] != L':' || full[2] != L'\\') {
        free(full);
        return NULL;
    }
    while (n > 3 && full[n - 1] == L'\\') full[--n] = 0;
    return full;
}

/* Relative access also depends on the implicit working directory. Pin its
   ancestors once, allowing Unicode in the environment's own path. */
int64_t tea_pack_cwd(void) {
    wchar_t *w = pack_absolute(".");
    if (!w) return -1;
    PackDir *d = calloc(1, sizeof(*d) + (wcslen(w) + 1) * sizeof(HANDLE));
    if (!d) {
        free(w);
        return -1;
    }
    for (wchar_t *part = w + 3; ; ) {
        wchar_t *sep = wcschr(part, L'\\');
        if (sep) *sep = 0;
        HANDLE h = pack_pin(w, 0);
        if (h == INVALID_HANDLE_VALUE) {
            free(w);
            tea_pack_close((intptr_t)d);
            return -1;
        }
        d->pins[d->count++] = h;
        if (!sep) break;
        *sep = L'\\';
        part = sep + 1;
    }
    free(w);
    return (intptr_t)d;
}

static BOOL pack_same(const BY_HANDLE_FILE_INFORMATION *a, const BY_HANDLE_FILE_INFORMATION *b) {
    return a->dwVolumeSerialNumber == b->dwVolumeSerialNumber &&
           a->nFileIndexHigh == b->nFileIndexHigh && a->nFileIndexLow == b->nFileIndexLow;
}

int64_t tea_pack_outside(int64_t dir, int64_t source) {
    PackDir *src = (PackDir *)(intptr_t)source;
    BY_HANDLE_FILE_INFORMATION root, here;
    if (!GetFileInformationByHandle(src->pins[src->count - 1], &root)) return 0;
    wchar_t *path = pack_absolute(tea_pack_path(dir));
    if (!path) return 0;
    BOOL ok = FALSE;
    for (;;) {
        HANDLE h = pack_pin(path, 0);
        if (h == INVALID_HANDLE_VALUE) break;
        BOOL got = GetFileInformationByHandle(h, &here);
        CloseHandle(h);
        if (!got || pack_same(&root, &here)) break;
        if (!path[3]) {
            ok = TRUE;
            break;
        }
        wchar_t *sep = wcsrchr(path, L'\\');
        if (sep == path + 2) ++sep;
        *sep = 0;
    }
    free(path);
    return ok;
}

/* Binary lengths are supplied separately. The first entry has no name for
   pack; unpack always supplies a validated parent-first sequence. */
typedef struct {
    const char *path;
    const char *data;
    int64_t size;
} PackItem;

typedef struct {
    wchar_t *path;
    HANDLE pin;
    BY_HANDLE_FILE_INFORMATION id;
} PackMade;

static BOOL pack_write(HANDLE file, const PackItem *item) {
    DWORD wrote;
    return item->size >= 0 && item->size <= INT_MAX &&
           WriteFile(file, item->data, (DWORD)item->size, &wrote, NULL) && wrote == item->size;
}

static wchar_t *pack_join(const wchar_t *parent, const char *name) {
    wchar_t *w = wide(name, 1);
    if (!w) return NULL;
    size_t n = wcslen(parent) + wcslen(w) + 2;
    wchar_t *full = n < COMMAND_CAP ? malloc(n * sizeof(*full)) : NULL;
    if (full) swprintf(full, n, L"%ls%ls%ls", parent, parent[wcslen(parent) - 1] == L'\\' ? L"" : L"\\", w);
    free(w);
    return full;
}

/* A case-sensitive directory can contain aliases even if a normal Win32
   lookup of the requested spelling fails. Reject those before staging. */
static BOOL pack_absent(const wchar_t *dir, const wchar_t *dst) {
    if (GetFileAttributesW(dst) != INVALID_FILE_ATTRIBUTES ||
        GetLastError() != ERROR_FILE_NOT_FOUND) return FALSE;
    wchar_t *pattern = pack_join(dir, "*");
    if (!pattern) return FALSE;
    WIN32_FIND_DATAW item;
    HANDLE it = FindFirstFileW(pattern, &item);
    DWORD error = GetLastError();
    free(pattern);
    if (it == INVALID_HANDLE_VALUE) return error == ERROR_FILE_NOT_FOUND;
    const wchar_t *leaf = wcsrchr(dst, L'\\') + 1;
    do {
        if (!_wcsicmp(leaf, item.cFileName) ||
            (item.cAlternateFileName[0] && !_wcsicmp(leaf, item.cAlternateFileName))) {
            FindClose(it);
            return FALSE;
        }
    } while (FindNextFileW(it, &item));
    error = GetLastError();
    FindClose(it);
    return error == ERROR_NO_MORE_FILES;
}

/* Rename the actual staged object in its parent. Do not enable replacement
   or fall back to copying. An intervening destination must win the race. */
static BOOL pack_rename(HANDLE stage, const wchar_t *dst) {
    DWORD bytes = (DWORD)(wcslen(dst) * sizeof(wchar_t));
    DWORD n = sizeof(FILE_RENAME_INFO) + bytes;
    FILE_RENAME_INFO *info = calloc(1, n);
    if (!info) return FALSE;
    info->ReplaceIfExists = FALSE;
    info->FileNameLength = bytes;
    memcpy(info->FileName, dst, bytes);
    BOOL ok = SetFileInformationByHandle(stage, FileRenameInfo, info, n);
    free(info);
    return ok;
}

/* Roll back only the objects we created. The stage is still pinned and
   its ancestors cannot be renamed. Never follow a newly introduced link. */
static void pack_undo(PackMade *made, BOOL dir) {
    if (lock_kind(made->path) != (dir ? 2 : 1)) return;
    HANDLE h = CreateFileW(made->path, DELETE | FILE_READ_ATTRIBUTES, 0, NULL, OPEN_EXISTING,
                           FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    BY_HANDLE_FILE_INFORMATION id;
    FILE_DISPOSITION_INFO discard = {TRUE};
    if (GetFileInformationByHandle(h, &id) && pack_same(&id, &made->id))
        SetFileInformationByHandle(h, FileDispositionInfo, &discard, sizeof(discard));
    CloseHandle(h);
}

int64_t tea_pack_publish(int64_t parent, const char *leaf, const PackItem *items, int64_t count) {
    if (count < 1 || count > 16386 || !tea_pack_member(leaf)) return 0;
    BOOL tree = items[0].path != NULL;
    char tmp[64];
    snprintf(tmp, sizeof(tmp), ".tea-%s-%lu", tree ? "unpack" : "pack", GetCurrentProcessId());
    if (!_stricmp(tmp, leaf)) return 0;
    wchar_t *dir = pack_absolute(tea_pack_path(parent));
    if (!dir) return 0;
    wchar_t *dst = pack_join(dir, leaf), *path = pack_join(dir, tmp);
    HANDLE stage = INVALID_HANDLE_VALUE;
    PackMade *made = NULL;
    int64_t used = 0;
    BOOL ok = FALSE;
    if (!dst || !path || !pack_absent(dir, dst)) goto done;
    if (!tree) {
        stage = CreateFileW(path, GENERIC_WRITE | DELETE, 0, NULL, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL, NULL);
        if (stage == INVALID_HANDLE_VALUE || !pack_write(stage, items)) goto done;
    } else {
        made = calloc((size_t)count, sizeof(*made));
        if (!made || !CreateDirectoryW(path, NULL)) goto done;
        stage = pack_pin(path, DELETE);
        if (stage == INVALID_HANDLE_VALUE) {
            RemoveDirectoryW(path);
            goto done;
        }
        for (int64_t i = 0; i < count; ++i) {
            const PackItem *item = &items[i];
            PackMade *entry = &made[i];
            if (!item->path || !tea_pack_member(item->path)) goto done;
            entry->path = pack_join(path, item->path);
            if (!entry->path) goto done;
            if (item->size == -1) {
                if (!CreateDirectoryW(entry->path, NULL)) goto done;
                HANDLE h = pack_pin(entry->path, 0);
                if (h == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(h, &entry->id)) {
                    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
                    RemoveDirectoryW(entry->path);
                    goto done;
                }
                entry->pin = h;
                ++used;
            } else {
                HANDLE h = CreateFileW(entry->path, GENERIC_WRITE | DELETE | FILE_READ_ATTRIBUTES,
                                       0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
                if (h == INVALID_HANDLE_VALUE) goto done;
                if (!GetFileInformationByHandle(h, &entry->id)) {
                    FILE_DISPOSITION_INFO discard = {TRUE};
                    SetFileInformationByHandle(h, FileDispositionInfo, &discard, sizeof(discard));
                    CloseHandle(h);
                    goto done;
                }
                ++used;
                BOOL wrote = pack_write(h, item);
                if (!CloseHandle(h) || !wrote) goto done;
            }
        }
        /* Windows can refuse a directory rename with open descendants. */
        for (int64_t i = 0; i < used; ++i) {
            if (made[i].pin) CloseHandle(made[i].pin);
            made[i].pin = NULL;
        }
    }
    ok = pack_rename(stage, dst);
done:
    while (used) {
        --used;
        if (made[used].pin) CloseHandle(made[used].pin);
        if (!ok) pack_undo(&made[used], items[used].size == -1);
    }
    if (made) {
        for (int64_t i = 0; i < count; ++i) free(made[i].path);
        free(made);
    }
    if (stage != INVALID_HANDLE_VALUE) {
        FILE_DISPOSITION_INFO discard = {TRUE};
        if (!ok) SetFileInformationByHandle(stage, FileDispositionInfo, &discard, sizeof(discard));
        CloseHandle(stage);
    }
    free(path);
    free(dst);
    free(dir);
    return ok;
}
