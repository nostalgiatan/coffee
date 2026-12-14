/* One anonymous mapping per trusted request. No user strings on the child
   command line, no result file in the child, no protocol on stdout. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

enum { REQUEST = 0x43464a57, RETURNED = 1, SYSTEM_ERROR = 16 };
typedef struct {
    int64_t tag, status, value;
    int64_t argc, is_void, args[8], n;
    char bytes[]; /* packed .cflib bytes followed by the NUL-terminated export */
} Request;

extern int64_t cfjit_worker_invoke(const void *, int64_t, const char *,
                                   const int64_t *, int64_t, int64_t, int64_t *);

/* JIT code lacks Win64 unwind tables, so an unhandled exception filter
   alone may never run. Report fatal hardware faults before unwinding, in
   the disposable child only. Leave other exceptions to the runtime. */
static LONG WINAPI hardware_fault(EXCEPTION_POINTERS *e) {
    switch (e->ExceptionRecord->ExceptionCode) {
    case EXCEPTION_ACCESS_VIOLATION:
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_STACK_OVERFLOW:
    case EXCEPTION_INT_OVERFLOW:
        TerminateProcess(GetCurrentProcess(), e->ExceptionRecord->ExceptionCode);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static LONG WINAPI crashed(EXCEPTION_POINTERS *e) {
    TerminateProcess(GetCurrentProcess(), e->ExceptionRecord->ExceptionCode);
    return EXCEPTION_EXECUTE_HANDLER;
}

int64_t cfjit_worker_child(int64_t mapping, int64_t size) {
    if (!mapping || size <= (int64_t)sizeof(Request))
        return 64;
    HANDLE handle = (HANDLE)(uintptr_t)mapping;
    Request *r = MapViewOfFile(handle, FILE_MAP_WRITE, 0, 0, (SIZE_T)size);
    if (!r)
        return 64;
    CloseHandle(handle);
    if (r->tag != REQUEST || r->status || r->argc < 0 || r->argc > 8 ||
        (r->is_void != 0 && r->is_void != 1) || r->n <= 0 ||
        r->n >= size - (int64_t)sizeof(Request) - 1 ||
        r->bytes[size - sizeof(Request) - 1] != 0) {
        UnmapViewOfFile(r);
        return 64;
    }
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    SetUnhandledExceptionFilter(crashed);
    AddVectoredExceptionHandler(1, hardware_fault);
    int64_t rc = cfjit_worker_invoke(r->bytes, r->n, r->bytes + r->n,
                                     r->args, r->argc, r->is_void, &r->value);
    r->status = rc ? rc : RETURNED;
    UnmapViewOfFile(r);
    return 0;
}

static int supervise(HANDLE child, ULONGLONG start, DWORD timeout, Request *r,
                     int64_t *out) {
    ULONGLONG elapsed = GetTickCount64() - start;
    DWORD wait = WaitForSingleObject(child, !timeout ? INFINITE :
                                      elapsed >= timeout ? 0 : timeout - (DWORD)elapsed);
    if (wait != WAIT_OBJECT_0) {
        /* A racing exit can make TerminateProcess fail with ACCESS_DENIED.
           Still wait for the process object and discard the late reply. */
        if (!TerminateProcess(child, 124) && GetLastError() != ERROR_ACCESS_DENIED)
            return SYSTEM_ERROR;
        if (WaitForSingleObject(child, INFINITE) != WAIT_OBJECT_0)
            return SYSTEM_ERROR;
        return wait == WAIT_TIMEOUT ? 124 : SYSTEM_ERROR;
    }
    DWORD code;
    if (!GetExitCodeProcess(child, &code))
        return SYSTEM_ERROR;
    /* Native exception statuses, excluding ordinary negative exits such as -1. */
    if ((code & 0xffff0000u) == 0xc0000000u || (code & 0xffff0000u) == 0x80000000u)
        return 15;
    if (code || !r->status)
        return 14;
    if (r->status == 12 || r->status == 13)
        return (int)r->status;
    if (r->status != RETURNED)
        return SYSTEM_ERROR;
    *out = r->value;
    return 0;
}

static int launch(HANDLE mapping, DWORD size, DWORD timeout, Request *r, int64_t *out) {
    wchar_t exe[32768], line[96];
    DWORD n = GetModuleFileNameW(NULL, exe, 32768);
    if (!n || n >= 32768 || swprintf(line, 96, L"cfjit.exe --worker-child %lu %lu",
                                     (DWORD)(uintptr_t)mapping, size) < 0)
        return SYSTEM_ERROR;

    /* Explicit inheritance list: only the mapping and copies of stdio. */
    STARTUPINFOEXW si = {0};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    HANDLE handles[4] = {mapping};
    HANDLE self = GetCurrentProcess();
    int rc = SYSTEM_ERROR;
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &bytes);
    si.lpAttributeList = malloc(bytes);
    if (!si.lpAttributeList || !InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes)) {
        free(si.lpAttributeList);
        return rc;
    }
    const DWORD streams[] = {STD_INPUT_HANDLE, STD_OUTPUT_HANDLE, STD_ERROR_HANDLE};
    for (int i = 0; i < 3; ++i)
        if (!DuplicateHandle(self, GetStdHandle(streams[i]), self, &handles[i+1],
                             0, TRUE, DUPLICATE_SAME_ACCESS))
            goto done;
    si.StartupInfo.hStdInput = handles[1];
    si.StartupInfo.hStdOutput = handles[2];
    si.StartupInfo.hStdError = handles[3];
    if (!UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                   handles, sizeof(handles), NULL, NULL))
        goto done;
    PROCESS_INFORMATION pi;
    ULONGLONG start = GetTickCount64();
    if (CreateProcessW(exe, line, NULL, NULL, TRUE, EXTENDED_STARTUPINFO_PRESENT,
                       NULL, NULL, &si.StartupInfo, &pi)) {
        CloseHandle(pi.hThread);
        rc = supervise(pi.hProcess, start, timeout, r, out);
        CloseHandle(pi.hProcess);
    }
done:
    DeleteProcThreadAttributeList(si.lpAttributeList);
    free(si.lpAttributeList);
    for (int i = 1; i < 4; ++i)
        if (handles[i])
            CloseHandle(handles[i]);
    return rc;
}

int64_t cfjit_worker_spawn(const void *data, int64_t n, const char *name,
                           const int64_t *args, int64_t argc, int64_t is_void,
                           int64_t timeout_ms, int64_t *out) {
    size_t len = strlen(name) + 1;
    if (argc < 0 || argc > 8 || n <= 0 || n > INT32_MAX ||
        sizeof(Request) + n + len > INT32_MAX)
        return SYSTEM_ERROR;
    DWORD size = (DWORD)(sizeof(Request) + n + len);
    SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, size, NULL);
    if (!mapping)
        return SYSTEM_ERROR;
    Request *r = MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, size);
    int rc = SYSTEM_ERROR;
    if (r) {
        r->tag = REQUEST;
        r->argc = argc;
        r->is_void = is_void;
        memcpy(r->args, args, argc * sizeof(*args));
        r->n = n;
        memcpy(r->bytes, data, n);
        memcpy(r->bytes + n, name, len);
        rc = launch(mapping, size, (DWORD)timeout_ms, r, out);
        UnmapViewOfFile(r);
    }
    CloseHandle(mapping);
    return rc;
}

/* Match the UTF-8 paths of __wrap_open on failed publication. */
int __wrap_remove(const char *path) {
    wchar_t wide[32768];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 32768))
        return -1;
    return DeleteFileW(wide) ? 0 : -1;
}
