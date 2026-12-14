/* Included by tea.c. All paths are single ASCII leaves in the pinned cwd.
   Share neither writes nor deletes. Never reopen by name after validation. */
#include <dpapi.h>

static BOOL update_info(HANDLE file, BY_HANDLE_FILE_INFORMATION *info, BOOL replace) {
    return GetFileType(file) == FILE_TYPE_DISK && GetFileInformationByHandle(file, info) &&
           info->nNumberOfLinks == 1 &&
           !(info->dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY |
                                       FILE_ATTRIBUTE_DEVICE | (replace ? FILE_ATTRIBUTE_READONLY : 0)));
}

int64_t tea_update_open(const char *path, int64_t replace) {
    wchar_t *w = wide(path, 1);
    if (!w || !pack_component(w)) {
        free(w);
        return -1;
    }
    HANDLE h = CreateFileW(w, GENERIC_READ | (replace ? DELETE : 0), FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        free(w);
        return error == ERROR_FILE_NOT_FOUND ? -2 : -1;
    }
    BY_HANDLE_FILE_INFORMATION info;
    BOOL ok = update_info(h, &info, replace != 0) && pack_exact(w, w) == 1;
    free(w);
    if (ok) return (intptr_t)h;
    CloseHandle(h);
    return -1;
}

int64_t tea_update_pin(const char *path, const char *before, int64_t size, int64_t replace) {
    int64_t h = tea_update_open(path, replace);
    if (h < 0) return -1;
    if (unchanged((HANDLE)(intptr_t)h, before, size, replace != 0)) return h;
    CloseHandle((HANDLE)(intptr_t)h);
    return -1;
}

int64_t tea_update_id(int64_t handle) {
    BY_HANDLE_FILE_INFORMATION info;
    if (!update_info((HANDLE)(intptr_t)handle, &info, FALSE)) return 0;
    return (int64_t)(((uint64_t)info.nFileIndexHigh << 32) | info.nFileIndexLow);
}

int64_t tea_update_size(int64_t handle) {
    LARGE_INTEGER size;
    if (!GetFileSizeEx((HANDLE)(intptr_t)handle, &size) || size.QuadPart > INT_MAX) return -1;
    return size.QuadPart;
}

int64_t tea_update_close(int64_t handle, int64_t discard) {
    HANDLE h = (HANDLE)(intptr_t)handle;
    FILE_DISPOSITION_INFO remove = {TRUE};
    BY_HANDLE_FILE_INFORMATION info;
    BOOL ok = !discard || (update_info(h, &info, TRUE) &&
                           SetFileInformationByHandle(h, FileDispositionInfo, &remove, sizeof(remove)));
    return CloseHandle(h) && ok;
}

/* Bind the user-scoped DPAPI envelope to this directory and this exact
   journal file. A copied journal (even in the same checkout) is not a
   capability to dispose of other files. Neither operation can prompt. */
static BOOL update_context(int64_t cwd, HANDLE journal, DWORD context[6]) {
    PackDir *dir = (PackDir *)(intptr_t)cwd;
    BY_HANDLE_FILE_INFORMATION root, file;
    if (!GetFileInformationByHandle(dir->pins[dir->count - 1], &root) ||
        !update_info(journal, &file, TRUE) || file.dwVolumeSerialNumber != root.dwVolumeSerialNumber ||
        !(file.nFileIndexLow | file.nFileIndexHigh) || !(root.nFileIndexLow | root.nFileIndexHigh))
        return FALSE;
    context[0] = 0x54454131; /* TEA1 */
    context[1] = root.dwVolumeSerialNumber;
    context[2] = root.nFileIndexHigh;
    context[3] = root.nFileIndexLow;
    context[4] = file.nFileIndexHigh;
    context[5] = file.nFileIndexLow;
    return TRUE;
}

enum { UPDATE_MAX_BLOB = 4096 };

static BOOL update_seal(int64_t cwd, HANDLE file, const char *data, int64_t size) {
    DWORD context[6], wrote;
    DATA_BLOB entropy = {sizeof(context), (BYTE *)context}, input = {(DWORD)size, (BYTE *)data}, out;
    if (size < 1 || size > 512 || !update_context(cwd, file, context) ||
        !CryptProtectData(&input, NULL, &entropy, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out))
        return FALSE;
    BOOL ok = out.cbData <= UPDATE_MAX_BLOB &&
              WriteFile(file, &out.cbData, sizeof(DWORD), &wrote, NULL) && wrote == sizeof(DWORD) &&
              WriteFile(file, out.pbData, out.cbData, &wrote, NULL) && wrote == out.cbData;
    LocalFree(out.pbData);
    return ok;
}

/* A nonnegative directory token selects the protected journal. Plain
   inputs have already passed the recorded size check in Coffee. */
int64_t tea_update_read(int64_t handle, char *data, int64_t size, int64_t cwd) {
    HANDLE h = (HANDLE)(intptr_t)handle;
    DWORD got;
    if (cwd < 0)
        return size >= 0 && size == tea_update_size(handle) &&
               ReadFile(h, data, (DWORD)size, &got, NULL) && got == size ? size : -1;
    DWORD context[6], n;
    BYTE blob[UPDATE_MAX_BLOB];
    DATA_BLOB entropy = {sizeof(context), (BYTE *)context}, out;
    if (!update_context(cwd, h, context) ||
        !ReadFile(h, &n, sizeof(n), &got, NULL) || got != sizeof(n) || !n || n > sizeof(blob) ||
        tea_update_size(handle) != (int64_t)(n + sizeof(n)) ||
        !ReadFile(h, blob, n, &got, NULL) || got != n) return -1;
    DATA_BLOB input = {n, blob};
    if (!CryptUnprotectData(&input, NULL, &entropy, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out))
        return -1;
    int64_t result = -1;
    if (out.cbData && out.cbData <= size) {
        memcpy(data, out.pbData, out.cbData);
        result = out.cbData;
    }
    LocalFree(out.pbData);
    return result;
}

int64_t tea_update_stage(const char *path, const char *data, int64_t size, int64_t cwd) {
    wchar_t *w = wide(path, 1);
    HANDLE h = w && pack_component(w) ?
        CreateFileW(w, GENERIC_WRITE | FILE_READ_ATTRIBUTES | DELETE, 0, NULL, CREATE_NEW,
                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, NULL) : INVALID_HANDLE_VALUE;
    free(w);
    if (h == INVALID_HANDLE_VALUE) return -1;
    PackItem item = {NULL, data, size};
    BOOL wrote = cwd < 0 ? pack_write(h, &item) : update_seal(cwd, h, data, size);
    if (wrote && FlushFileBuffers(h)) return (intptr_t)h;
    tea_update_close((intptr_t)h, 1);
    return -1;
}

/* No replacement, even when restoring a backup. Never unlink by name. */
int64_t tea_update_move(int64_t handle, const char *dst) {
    HANDLE h = (HANDLE)(intptr_t)handle;
    BY_HANDLE_FILE_INFORMATION info;
    wchar_t *w = pack_absolute(dst);
    BOOL ok = w && update_info(h, &info, TRUE) && pack_rename(h, w);
    free(w);
    return ok;
}
