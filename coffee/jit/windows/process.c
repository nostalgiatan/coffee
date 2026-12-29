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
    int64_t argc, is_void, args[8], n, snap_n, sandbox, heap_mb;
    char rpc_tag[64];
    char bytes[]; /* .cflib (n), NUL-terminated export, optional rw state (snap_n) */
} Request;
/* Host callback RPC bridge for isolated Windows worker calls. */
enum { MAX_RPC = 32, MAX_RPC_NAME = 64 };
typedef struct {
    int64_t ncb;
    char names[MAX_RPC][MAX_RPC_NAME];
    int64_t cb_id;
    int64_t args[8];
    int64_t result;
} RpcBlock;

static HANDLE g_rpc_map = NULL;
static RpcBlock *g_rpc = NULL;
static HANDLE g_rpc_req = NULL;
static HANDLE g_rpc_rep = NULL;

static int64_t rpc_call(int64_t id, int64_t a0, int64_t a1, int64_t a2,
                        int64_t a3, int64_t a4, int64_t a5, int64_t a6, int64_t a7) {
    if (!g_rpc || !g_rpc_req || !g_rpc_rep || id < 0 || id >= g_rpc->ncb)
        ExitProcess(16);
    g_rpc->cb_id = id;
    g_rpc->args[0] = a0; g_rpc->args[1] = a1; g_rpc->args[2] = a2; g_rpc->args[3] = a3;
    g_rpc->args[4] = a4; g_rpc->args[5] = a5; g_rpc->args[6] = a6; g_rpc->args[7] = a7;
    if (!SetEvent(g_rpc_req))
        ExitProcess(16);
    if (WaitForSingleObject(g_rpc_rep, INFINITE) != WAIT_OBJECT_0)
        ExitProcess(16);
    return g_rpc->result;
}

#define RPC_STUB(N) \
    static int64_t rpc_stub_##N(int64_t a0, int64_t a1, int64_t a2, int64_t a3, \
                                int64_t a4, int64_t a5, int64_t a6, int64_t a7) { \
        return rpc_call(N, a0, a1, a2, a3, a4, a5, a6, a7); \
    }
RPC_STUB(0)  RPC_STUB(1)  RPC_STUB(2)  RPC_STUB(3)
RPC_STUB(4)  RPC_STUB(5)  RPC_STUB(6)  RPC_STUB(7)
RPC_STUB(8)  RPC_STUB(9)  RPC_STUB(10) RPC_STUB(11)
RPC_STUB(12) RPC_STUB(13) RPC_STUB(14) RPC_STUB(15)
RPC_STUB(16) RPC_STUB(17) RPC_STUB(18) RPC_STUB(19)
RPC_STUB(20) RPC_STUB(21) RPC_STUB(22) RPC_STUB(23)
RPC_STUB(24) RPC_STUB(25) RPC_STUB(26) RPC_STUB(27)
RPC_STUB(28) RPC_STUB(29) RPC_STUB(30) RPC_STUB(31)
#undef RPC_STUB

static int64_t (*const rpc_stubs[MAX_RPC])(int64_t, int64_t, int64_t, int64_t,
                                           int64_t, int64_t, int64_t, int64_t) = {
    rpc_stub_0,  rpc_stub_1,  rpc_stub_2,  rpc_stub_3,
    rpc_stub_4,  rpc_stub_5,  rpc_stub_6,  rpc_stub_7,
    rpc_stub_8,  rpc_stub_9,  rpc_stub_10, rpc_stub_11,
    rpc_stub_12, rpc_stub_13, rpc_stub_14, rpc_stub_15,
    rpc_stub_16, rpc_stub_17, rpc_stub_18, rpc_stub_19,
    rpc_stub_20, rpc_stub_21, rpc_stub_22, rpc_stub_23,
    rpc_stub_24, rpc_stub_25, rpc_stub_26, rpc_stub_27,
    rpc_stub_28, rpc_stub_29, rpc_stub_30, rpc_stub_31,
};

static int open_rpc_channel(const char *tag) {
    if (!tag || !*tag)
        return 0;
    wchar_t wtag[128], wname[192];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, tag, -1, wtag, 128))
        return -1;
    swprintf(wname, 192, L"Local\\cfjit-rpc-%ls", wtag);
    g_rpc_map = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, wname);
    if (!g_rpc_map)
        return -1;
    g_rpc = (RpcBlock *)MapViewOfFile(g_rpc_map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(RpcBlock));
    swprintf(wname, 192, L"Local\\cfjit-rpc-req-%ls", wtag);
    g_rpc_req = OpenEventW(EVENT_ALL_ACCESS, FALSE, wname);
    swprintf(wname, 192, L"Local\\cfjit-rpc-rep-%ls", wtag);
    g_rpc_rep = OpenEventW(EVENT_ALL_ACCESS, FALSE, wname);
    if (!g_rpc || !g_rpc_req || !g_rpc_rep)
        return -1;
    return 0;
}

static void close_rpc_channel(void) {
    if (g_rpc) { UnmapViewOfFile(g_rpc); g_rpc = NULL; }
    if (g_rpc_map) { CloseHandle(g_rpc_map); g_rpc_map = NULL; }
    if (g_rpc_req) { CloseHandle(g_rpc_req); g_rpc_req = NULL; }
    if (g_rpc_rep) { CloseHandle(g_rpc_rep); g_rpc_rep = NULL; }
}

int64_t cfjit_rpc_bind(const char *name) {
    if (!g_rpc || !name || !*name)
        return 0;
    for (int64_t i = 0; i < g_rpc->ncb && i < MAX_RPC; ++i) {
        if (strcmp(g_rpc->names[i], name) == 0)
            return (int64_t)(uintptr_t)rpc_stubs[i];
    }
    return 0;
}


#ifdef CFJIT_PORTABLE
extern int64_t cfjit_worker_invoke(const void *, int64_t, const char *,
                                   const int64_t *, int64_t, int64_t, int64_t *);
#else
extern int64_t cfjit_worker_invoke(const void *, int64_t, const char *,
                                   const int64_t *, int64_t, int64_t, int64_t *,
                                   const void *, int64_t, int64_t, int64_t);
#endif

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

/* Apply Win32 Job Object containment for CFJIT_SANDBOX.
 * Limits active processes to 1, blocks UI/handle escapes, kills on close,
 * and caps process memory when heap_mb > 0. */
static int apply_windows_sandbox(int64_t heap_mb) {
    HANDLE job = CreateJobObjectW(NULL, NULL);
    if (!job)
        return -1;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION ext = {0};
    ext.BasicLimitInformation.LimitFlags =
        JOB_OBJECT_LIMIT_ACTIVE_PROCESS |
        JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION |
        JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    ext.BasicLimitInformation.ActiveProcessLimit = 1;
    if (heap_mb > 0) {
        ext.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_PROCESS_MEMORY;
        ext.ProcessMemoryLimit = (SIZE_T)heap_mb * 1024u * 1024u;
    }
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &ext, sizeof(ext))) {
        CloseHandle(job);
        return -1;
    }
    JOBOBJECT_BASIC_UI_RESTRICTIONS ui = {0};
    ui.UIRestrictionsClass = JOB_OBJECT_UILIMIT_ALL;
    (void)SetInformationJobObject(job, JobObjectBasicUIRestrictions, &ui, sizeof(ui));
    if (!AssignProcessToJobObject(job, GetCurrentProcess())) {
        CloseHandle(job);
        return -1;
    }
    return 0;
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
    int64_t payload = size - (int64_t)sizeof(Request);
    if (r->tag != REQUEST || r->status || r->argc < 0 || r->argc > 8 ||
        (r->is_void != 0 && r->is_void != 1) || r->n <= 0 || r->snap_n < 0 ||
        r->n >= payload - 1 || r->snap_n > payload - r->n - 1) {
        UnmapViewOfFile(r);
        return 64;
    }
    int64_t name_area = payload - r->n - r->snap_n;
    if (name_area <= 1 || r->bytes[r->n + name_area - 1] != 0) {
        UnmapViewOfFile(r);
        return 64;
    }
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    SetUnhandledExceptionFilter(crashed);
    AddVectoredExceptionHandler(1, hardware_fault);
    if (r->sandbox && r->rpc_tag[0]) {
        UnmapViewOfFile(r);
        return 18;
    }
    if (r->sandbox && apply_windows_sandbox(r->heap_mb) != 0) {
        UnmapViewOfFile(r);
        return 18;
    }
    if (r->rpc_tag[0] && open_rpc_channel(r->rpc_tag) != 0) {
        close_rpc_channel();
        UnmapViewOfFile(r);
        return SYSTEM_ERROR;
    }
#ifdef CFJIT_PORTABLE
    int64_t rc = cfjit_worker_invoke(r->bytes, r->n, r->bytes + r->n,
                                     r->args, r->argc, r->is_void, &r->value);
#else
    const char *snap_ptr = r->snap_n > 0 ? r->bytes + r->n + name_area : NULL;
    int64_t rc = cfjit_worker_invoke(r->bytes, r->n, r->bytes + r->n,
                                     r->args, r->argc, r->is_void, &r->value,
                                     snap_ptr, r->snap_n, r->sandbox, r->heap_mb);
#endif
    close_rpc_channel();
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
    if (r->status == 12 || r->status == 13 || r->status == 18)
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
    /* Preserve job membership. For async calls the DLL assigned this
     * supervisor before its first instruction, so the execution child
     * stays in the same cancellable tree without inheriting a job handle. */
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
                           int64_t timeout_ms, int64_t *out,
                           const void *snap, int64_t snap_n,
                           const char *rpc_tag, int64_t sandbox, int64_t heap_mb) {
    size_t len = strlen(name) + 1;
    if (argc < 0 || argc > 8 || n <= 0 || n > INT32_MAX || snap_n < 0 ||
        (snap_n > 0 && !snap) ||
        sizeof(Request) + (size_t)n + len + (size_t)snap_n > INT32_MAX)
        return SYSTEM_ERROR;
    DWORD size = (DWORD)(sizeof(Request) + (size_t)n + len + (size_t)snap_n);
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
        r->snap_n = snap_n;
        r->sandbox = sandbox;
        r->heap_mb = heap_mb;
        memset(r->rpc_tag, 0, sizeof(r->rpc_tag));
        if (rpc_tag && *rpc_tag) {
            size_t rlen = strlen(rpc_tag);
            if (rlen >= sizeof(r->rpc_tag)) rlen = sizeof(r->rpc_tag) - 1;
            memcpy(r->rpc_tag, rpc_tag, rlen);
        }
        memcpy(r->bytes, data, n);
        memcpy(r->bytes + n, name, len);
        if (snap_n > 0)
            memcpy(r->bytes + n + len, snap, (size_t)snap_n);
        rc = launch(mapping, size, (DWORD)timeout_ms, r, out);
        UnmapViewOfFile(r);
    }
    CloseHandle(mapping);
    return rc;
}

int64_t cfjit_worker_spawn_basic(const void *data, int64_t n, const char *name,
                                 const int64_t *args, int64_t argc, int64_t is_void,
                                 int64_t timeout_ms, int64_t *out) {
    return cfjit_worker_spawn(data, n, name, args, argc, is_void, timeout_ms, out,
                              NULL, 0, "", 0, 0);
}

#ifdef CFJIT_PORTABLE
int64_t cfjit_win_pending(int64_t ctx) {
    (void)ctx;
    return 0;
}

void cfjit_win_snapshot_register(int64_t ctx, const char *name, void *fn_addr) {
    (void)ctx; (void)name; (void)fn_addr;
}

void cfjit_win_snapshot_record(int64_t ctx, int64_t mod_h, const void *data,
                               int64_t len, int64_t base, int64_t data_at,
                               int64_t rw_size) {
    (void)ctx; (void)mod_h; (void)data; (void)len; (void)base; (void)data_at; (void)rw_size;
}

void cfjit_win_snapshot_drop(int64_t ctx, int64_t mod_h) {
    (void)ctx; (void)mod_h;
}
#endif

/* Match the UTF-8 paths of __wrap_open on failed publication. */
int __wrap_remove(const char *path) {
    wchar_t wide[32768];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 32768))
        return -1;
    return DeleteFileW(wide) ? 0 : -1;
}
