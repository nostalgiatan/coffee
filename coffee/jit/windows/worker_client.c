/* Cross-platform worker API (cfjit_run, cfjit_run_i64v_worker,
 * cfjit_run_void_worker) for the Windows x86-64 DLL.
 * Launches the matching cfjit.exe --worker executable in a fresh process.
 * Sandboxed execution fails closed with -8 (never falls back to native). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "worker_internal.h"

enum { MAX_ARGS = 8, MAX_TIMEOUT_MS = 2147483647 };

static volatile LONG64 worker_seq = 0;

static void set_err(char *err, int64_t errn, const char *msg) {
    if (!err || errn <= 0)
        return;
    size_t cap = (size_t)errn;
    size_t len = strlen(msg);
    if (len >= cap)
        len = cap - 1;
    memcpy(err, msg, len);
    err[len] = '\0';
}

static void clear_err(char *err, int64_t errn) {
    if (err && errn > 0)
        err[0] = '\0';
}

static int utf8_to_wide(const char *src, wchar_t *dst, int dst_cap) {
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, src, -1, dst, dst_cap);
}

static int write_all_file(const wchar_t *path, const void *data, int64_t n, HANDLE cancel) {
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                           FILE_ATTRIBUTE_TEMPORARY, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return -1;
    const unsigned char *p = (const unsigned char *)data;
    int64_t rem = n;
    while (rem > 0) {
        DWORD limit = cancel ? 1024 * 1024 : 0x40000000;
        DWORD chunk = rem > limit ? limit : (DWORD)rem;
        DWORD wrote = 0;
        if ((cancel && WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT) ||
            !WriteFile(f, p, chunk, &wrote, NULL) || wrote == 0) {
            CloseHandle(f);
            DeleteFileW(path);
            return -1;
        }
        p += wrote;
        rem -= wrote;
    }
    if (!CloseHandle(f)) {
        DeleteFileW(path);
        return -1;
    }
    return 0;
}

static int read_reply(const wchar_t *path, int is_void, int64_t *out) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return -1;
    char buf[128];
    DWORD got = 0;
    BOOL ok = ReadFile(f, buf, (DWORD)(sizeof(buf) - 1), &got, NULL);
    CloseHandle(f);
    if (!ok || got == 0 || got >= sizeof(buf) - 1)
        return -1;
    buf[got] = '\0';
    if (is_void)
        return strcmp(buf, "void\n") == 0 ? 0 : -1;
    if (strncmp(buf, "i64 ", 4) != 0)
        return -1;
    char *end = NULL;
    errno = 0;
    long long v = strtoll(buf + 4, &end, 10);
    if (errno != 0 || end == buf + 4 || strcmp(end, "\n") != 0)
        return -1;
    *out = (int64_t)v;
    return 0;
}

static int append_wstr(wchar_t **buf, size_t *len, size_t *cap, const wchar_t *s) {
    size_t add = wcslen(s);
    if (*len + add + 1 > *cap) {
        size_t ncap = (*cap ? *cap * 2 : 512) + add;
        wchar_t *nbuf = (wchar_t *)realloc(*buf, ncap * sizeof(wchar_t));
        if (!nbuf)
            return -1;
        *buf = nbuf;
        *cap = ncap;
    }
    memcpy(*buf + *len, s, add * sizeof(wchar_t));
    *len += add;
    (*buf)[*len] = L'\0';
    return 0;
}

static int append_quoted(wchar_t **buf, size_t *len, size_t *cap, const wchar_t *arg) {
    /* Conservative Windows command-line quoting for paths and symbol names. */
    if (append_wstr(buf, len, cap, L"\"") != 0)
        return -1;
    for (const wchar_t *p = arg; *p; ++p) {
        if (*p == L'"') {
            if (append_wstr(buf, len, cap, L"\\\"") != 0)
                return -1;
        } else {
            wchar_t one[2] = {*p, L'\0'};
            if (append_wstr(buf, len, cap, one) != 0)
                return -1;
        }
    }
    return append_wstr(buf, len, cap, L"\"");
}

enum { MAX_RPC = 32, MAX_RPC_NAME = 64 };
typedef struct {
    int64_t ncb;
    char names[MAX_RPC][MAX_RPC_NAME];
    int64_t cb_id;
    int64_t args[8];
    int64_t result;
} RpcBlock;

typedef int64_t (*RpcHostFn)(int64_t, int64_t, int64_t, int64_t,
                             int64_t, int64_t, int64_t, int64_t);

/* The outer worker launches --worker-child itself. Assign the suspended
 * outer process before it can run so both levels belong to this private,
 * non-inheritable job. Never change the job containing the host. */
static HANDLE worker_tree(void) {
    HANDLE tree = CreateJobObjectW(NULL, NULL);
    if (tree) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {0};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(tree, JobObjectExtendedLimitInformation,
                                     &limits, sizeof(limits))) {
            CloseHandle(tree);
            return NULL;
        }
    }
    return tree;
}

/* Job accounting can reach zero before all process handles are signalled.
 * Pin the current descendants before terminating the job, and wait for
 * actual exit. No process is ever killed by PID. Membership verification
 * avoids waiting on unrelated processes after PID reuse. */
static void stop_tree(HANDLE tree, PROCESS_INFORMATION *pi) {
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info;
    JOBOBJECT_BASIC_PROCESS_ID_LIST *list = NULL;
    DWORD count = 0;
    if (QueryInformationJobObject(tree, JobObjectBasicAccountingInformation,
                                  &info, sizeof(info), NULL)) {
        /* Leave space for the inner process during startup. */
        SIZE_T cap = (SIZE_T)info.ActiveProcesses + 1;
        SIZE_T bytes = sizeof(*list) + cap * sizeof(ULONG_PTR);
        if (bytes <= MAXDWORD)
            list = malloc(bytes);
        if (list && QueryInformationJobObject(tree, JobObjectBasicProcessIdList,
                                               list, (DWORD)bytes, NULL)) {
            for (DWORD i = 0; i < list->NumberOfProcessIdsInList; ++i) {
                DWORD pid = (DWORD)list->ProcessIdList[i];
                if (pid == pi->dwProcessId)
                    continue;
                HANDLE child = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                                           FALSE, pid);
                BOOL member = FALSE;
                if (child && IsProcessInJob(child, tree, &member) && member)
                    list->ProcessIdList[count++] = (ULONG_PTR)child;
                else if (child)
                    CloseHandle(child);
            }
        }
    }
    /* Closing our sole handle is also a kill-on-close fallback. */
    TerminateJobObject(tree, 124);
    CloseHandle(tree);
    WaitForSingleObject(pi->hProcess, INFINITE);
    for (DWORD i = 0; i < count; ++i) {
        HANDLE child = (HANDLE)list->ProcessIdList[i];
        WaitForSingleObject(child, INFINITE);
        CloseHandle(child);
    }
    free(list);
}

static int service_worker(HANDLE process, HANDLE cancel, RpcBlock *rpc,
                          HANDLE req, HANDLE rep, const uintptr_t *callbacks,
                          int64_t count) {
    HANDLE waits[3];
    DWORD n = 0;
    if (cancel)
        waits[n++] = cancel;
    DWORD completion = WAIT_OBJECT_0 + n;
    waits[n++] = process;
    if (req)
        waits[n++] = req;
    for (;;) {
        /* The lowest signalled index wins, including after a host callback. */
        DWORD wr = WaitForMultipleObjects(n, waits, FALSE, INFINITE);
        if (wr == completion)
            return 0;
        if (!req || wr != completion + 1)
            return -1;
        int64_t id = rpc->cb_id;
        if (id >= 0 && id < count && callbacks[id]) {
            RpcHostFn fn = (RpcHostFn)callbacks[id];
            rpc->result = fn(rpc->args[0], rpc->args[1], rpc->args[2], rpc->args[3],
                             rpc->args[4], rpc->args[5], rpc->args[6], rpc->args[7]);
        } else {
            rpc->result = 0;
        }
        if ((cancel && WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT) || !SetEvent(rep))
            return -1;
    }
}

int64_t cfjit_win_invoke_worker_rpc(const char *exe, const void *data, int64_t n,
                                    const char *name, const int64_t *args, int64_t argc,
                                    int64_t *out, int is_void, int64_t mode,
                                    int64_t timeout_ms, int64_t heap_mb,
                                    const void *snap, int64_t snap_n,
                                    const char *const *cb_names, const uintptr_t *cb_fns,
                                    int64_t cb_count, HANDLE cancel, char *err, int64_t errn) {
    if (!exe || !*exe || !data || n <= 0 || n > INT32_MAX) {
        set_err(err, errn, "missing worker executable or module");
        return -1;
    }
    if (!name || !*name || (!is_void && !out)) {
        set_err(err, errn, "invalid name or result pointer");
        return -1;
    }
    if (argc < 0 || argc > MAX_ARGS || (argc > 0 && !args)) {
        set_err(err, errn, "expected 0 to 8 integer arguments");
        return -1;
    }
    if (timeout_ms < 0 || timeout_ms > MAX_TIMEOUT_MS) {
        set_err(err, errn, "invalid timeout");
        return -1;
    }
    if (mode == CFJIT_WORKER) {
        if (heap_mb != 0) {
            set_err(err, errn, "invalid execution mode or heap limit");
            return -1;
        }
    } else if (mode == CFJIT_SANDBOX) {
        if (heap_mb < 0 || heap_mb > 4096 || cb_count > 0) {
            set_err(err, errn, "invalid sandbox limit or host callback requested");
            return -1;
        }
    } else {
        set_err(err, errn, "invalid execution mode or heap limit");
        return -1;
    }

    wchar_t wexe[32768];
    wchar_t entry_name[1024];
    if (!utf8_to_wide(exe, wexe, 32768) || !utf8_to_wide(name, entry_name, 1024)) {
        set_err(err, errn, "invalid UTF-8 in executable path or entry name");
        return -1;
    }

    wchar_t tmp_base[MAX_PATH];
    DWORD tlen = GetTempPathW(MAX_PATH, tmp_base);
    if (tlen == 0 || tlen >= MAX_PATH) {
        set_err(err, errn, "cannot locate temporary directory");
        return -6;
    }

    LONG64 seq = InterlockedIncrement64(&worker_seq);
    wchar_t dir[MAX_PATH + 64];
    wchar_t mod_path[MAX_PATH + 96];
    wchar_t res_path[MAX_PATH + 96];
    wchar_t snap_path[MAX_PATH + 96];
    if (swprintf(dir, sizeof(dir) / sizeof(dir[0]), L"%lscfjit-w-%lu-%llu-%lld",
                 tmp_base, (unsigned long)GetCurrentProcessId(),
                 (unsigned long long)GetTickCount64(), (long long)seq) < 0 ||
        !CreateDirectoryW(dir, NULL)) {
        set_err(err, errn, "cannot create worker staging directory");
        return -6;
    }
    swprintf(mod_path, sizeof(mod_path) / sizeof(mod_path[0]), L"%ls\\module.cflib", dir);
    swprintf(res_path, sizeof(res_path) / sizeof(res_path[0]), L"%ls\\result.txt", dir);
    swprintf(snap_path, sizeof(snap_path) / sizeof(snap_path[0]), L"%ls\\state.bin", dir);

    if (write_all_file(mod_path, data, n, cancel) != 0) {
        RemoveDirectoryW(dir);
        set_err(err, errn, "cannot write staged .cflib");
        return -6;
    }
    if (snap && snap_n > 0 && write_all_file(snap_path, snap, snap_n, cancel) != 0) {
        DeleteFileW(mod_path);
        RemoveDirectoryW(dir);
        set_err(err, errn, "cannot write staged snapshot");
        return -6;
    }

    wchar_t *cmd = NULL;
    size_t cmd_len = 0, cmd_cap = 0;
    int build_ok = 1;
    build_ok = build_ok && append_quoted(&cmd, &cmd_len, &cmd_cap, wexe) == 0;
    build_ok = build_ok && append_wstr(&cmd, &cmd_len, &cmd_cap, L" --worker") == 0;
    if (build_ok && mode == CFJIT_SANDBOX) {
        build_ok = append_wstr(&cmd, &cmd_len, &cmd_cap, L" --sandbox") == 0;
        if (build_ok && heap_mb > 0) {
            wchar_t mflag[64];
            swprintf(mflag, 64, L" --mem=%lld", (long long)heap_mb);
            build_ok = append_wstr(&cmd, &cmd_len, &cmd_cap, mflag) == 0;
        }
    }
    if (build_ok && timeout_ms > 0) {
        wchar_t tflag[64];
        swprintf(tflag, 64, L" --timeout-ms=%lld", (long long)timeout_ms);
        build_ok = append_wstr(&cmd, &cmd_len, &cmd_cap, tflag) == 0;
    }
    if (build_ok && snap && snap_n > 0) {
        build_ok = append_wstr(&cmd, &cmd_len, &cmd_cap, L" --snap=") == 0 &&
                   append_quoted(&cmd, &cmd_len, &cmd_cap, snap_path) == 0;
    }
    HANDLE rpc_map = NULL, rpc_req = NULL, rpc_rep = NULL;
    RpcBlock *rpc = NULL;
    if (build_ok && cb_count > 0) {
        if (cb_count > MAX_RPC) cb_count = MAX_RPC;
        wchar_t wtag[128], wname[192];
        swprintf(wtag, 128, L"%lu-%lld", (unsigned long)GetCurrentProcessId(), (long long)seq);
        swprintf(wname, 192, L"Local\\cfjit-rpc-%ls", wtag);
        rpc_map = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE,
                                     0, sizeof(RpcBlock), wname);
        if (rpc_map)
            rpc = (RpcBlock *)MapViewOfFile(rpc_map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(RpcBlock));
        swprintf(wname, 192, L"Local\\cfjit-rpc-req-%ls", wtag);
        rpc_req = CreateEventW(NULL, FALSE, FALSE, wname);
        swprintf(wname, 192, L"Local\\cfjit-rpc-rep-%ls", wtag);
        rpc_rep = CreateEventW(NULL, FALSE, FALSE, wname);
        if (!rpc || !rpc_req || !rpc_rep) {
            build_ok = 0;
        } else {
            memset(rpc, 0, sizeof(*rpc));
            rpc->ncb = cb_count;
            for (int64_t i = 0; i < cb_count; ++i) {
                size_t len = strlen(cb_names[i]);
                if (len >= MAX_RPC_NAME) len = MAX_RPC_NAME - 1;
                memcpy(rpc->names[i], cb_names[i], len);
                rpc->names[i][len] = '\0';
            }
            build_ok = append_wstr(&cmd, &cmd_len, &cmd_cap, L" --rpc=") == 0 &&
                       append_wstr(&cmd, &cmd_len, &cmd_cap, wtag) == 0;
        }
    }
    build_ok = build_ok && append_wstr(&cmd, &cmd_len, &cmd_cap, L" ") == 0;
    build_ok = build_ok && append_quoted(&cmd, &cmd_len, &cmd_cap, mod_path) == 0;
    build_ok = build_ok && append_wstr(&cmd, &cmd_len, &cmd_cap, L" ") == 0;
    build_ok = build_ok && append_quoted(&cmd, &cmd_len, &cmd_cap, entry_name) == 0;
    build_ok = build_ok && append_wstr(&cmd, &cmd_len, &cmd_cap,
                                       is_void ? L" void " : L" i64 ") == 0;
    build_ok = build_ok && append_quoted(&cmd, &cmd_len, &cmd_cap, res_path) == 0;
    for (int64_t i = 0; build_ok && i < argc; ++i) {
        wchar_t num[48];
        swprintf(num, 48, L" %lld", (long long)args[i]);
        build_ok = append_wstr(&cmd, &cmd_len, &cmd_cap, num) == 0;
    }

    int64_t rc = -6;
    HANDLE tree = NULL;
    if (!build_ok) {
        set_err(err, errn, "cannot build worker command line");
        goto cleanup;
    }

    STARTUPINFOW si = {0};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {0};
    DWORD flags = CREATE_NO_WINDOW;
    if (cancel) {
        if (WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT) {
            set_err(err, errn, "job cancelled");
            goto cleanup;
        }
        tree = worker_tree();
        if (!tree) {
            set_err(err, errn, "cannot create worker job");
            goto cleanup;
        }
        flags |= CREATE_SUSPENDED;
    }
    if (!CreateProcessW(wexe, cmd, NULL, NULL, FALSE, flags,
                        NULL, NULL, &si, &pi)) {
        set_err(err, errn, "cannot start cfjit worker");
        goto cleanup;
    }
    if (tree && (!AssignProcessToJobObject(tree, pi.hProcess) ||
                 WaitForSingleObject(cancel, 0) != WAIT_TIMEOUT ||
                 ResumeThread(pi.hThread) == (DWORD)-1)) {
        /* No user code has run and there can be no descendants yet. */
        if (TerminateProcess(pi.hProcess, 124))
            WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        set_err(err, errn, "cannot start supervised worker");
        goto cleanup;
    }
    CloseHandle(pi.hThread);
    if (service_worker(pi.hProcess, cancel, rpc, rpc_req, rpc_rep, cb_fns, cb_count)) {
        if (tree) {
            stop_tree(tree, &pi);
            tree = NULL;
        } else {
            if (TerminateProcess(pi.hProcess, 124))
                WaitForSingleObject(pi.hProcess, INFINITE);
        }
        CloseHandle(pi.hProcess);
        set_err(err, errn, "cancelled or failed worker supervision");
        goto cleanup;
    }
    DWORD code = 16;
    BOOL got_code = GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    if (!got_code) {
        set_err(err, errn, "cannot query worker exit status");
        goto cleanup;
    }

    switch (code) {
    case 0: {
        int64_t val = 0;
        if (read_reply(res_path, is_void, &val) != 0) {
            set_err(err, errn, "malformed or missing worker reply");
            rc = -6;
        } else {
            if (!is_void)
                *out = val;
            clear_err(err, errn);
            rc = 0;
        }
        break;
    }
    case 12:
        set_err(err, errn, "no matching module entry");
        rc = -2;
        break;
    case 13:
        set_err(err, errn, "cannot load .cflib on Windows or resolve imports");
        rc = -3;
        break;
    case 14:
        set_err(err, errn, "plugin exited without returning");
        rc = -4;
        break;
    case 15:
        set_err(err, errn, "plugin crashed");
        rc = -5;
        break;
    case 18:
        set_err(err, errn, "sandbox policy rejected execution");
        rc = -8;
        break;
    case 124:
        set_err(err, errn, "execution timed out");
        rc = -7;
        break;
    default:
        set_err(err, errn, "cannot supervise child process");
        rc = -6;
        break;
    }

cleanup:
    if (tree) CloseHandle(tree);
    if (rpc) UnmapViewOfFile(rpc);
    if (rpc_map) CloseHandle(rpc_map);
    if (rpc_req) CloseHandle(rpc_req);
    if (rpc_rep) CloseHandle(rpc_rep);
    free(cmd);
    if (snap && snap_n > 0)
        DeleteFileW(snap_path);
    DeleteFileW(res_path);
    DeleteFileW(mod_path);
    RemoveDirectoryW(dir);
    return rc;
}

int64_t cfjit_win_invoke_worker(const char *exe, const void *data, int64_t n,
                                const char *name, const int64_t *args, int64_t argc,
                                int64_t *out, int is_void, int64_t mode,
                                int64_t timeout_ms, int64_t heap_mb,
                                const void *snap, int64_t snap_n,
                                char *err, int64_t errn) {
    return cfjit_win_invoke_worker_rpc(exe, data, n, name, args, argc, out, is_void,
                                       mode, timeout_ms, heap_mb, snap, snap_n,
                                       NULL, NULL, 0, NULL, err, errn);
}

int64_t cfjit_run(const char *exe, const void *data, int64_t n, const char *name,
                  const int64_t *args, int64_t argc, int64_t *out, int64_t mode,
                  int64_t timeout_ms, int64_t heap_mb, char *err, int64_t errn) {
    return cfjit_win_invoke_worker(exe, data, n, name, args, argc, out, out == NULL,
                                   mode, timeout_ms, heap_mb, NULL, 0, err, errn);
}

int64_t cfjit_run_i64v_worker(const char *exe, const void *data, int64_t n,
                              const char *name, const int64_t *args, int64_t argc,
                              int64_t *out, int64_t timeout_ms, char *err, int64_t errn) {
    return cfjit_win_invoke_worker(exe, data, n, name, args, argc, out, 0,
                                   CFJIT_WORKER, timeout_ms, 0, NULL, 0, err, errn);
}

int64_t cfjit_run_void_worker(const char *exe, const void *data, int64_t n,
                              const char *name, const int64_t *args, int64_t argc,
                              int64_t timeout_ms, char *err, int64_t errn) {
    return cfjit_win_invoke_worker(exe, data, n, name, args, argc, NULL, 1,
                                   CFJIT_WORKER, timeout_ms, 0, NULL, 0, err, errn);
}

int cfjit_win_find_worker_exe(char *out_utf8, int cap) {
    HMODULE self = NULL;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            (LPCWSTR)(uintptr_t)&cfjit_win_find_worker_exe, &self))
        return -1;
    wchar_t wpath[32768];
    DWORD n = GetModuleFileNameW(self, wpath, 32768);
    if (!n || n >= 32768)
        return -1;
    wchar_t *slash = wcsrchr(wpath, L'\\');
    wchar_t *fslash = wcsrchr(wpath, L'/');
    if (fslash && (!slash || fslash > slash))
        slash = fslash;
    if (!slash)
        return -1;
    size_t dir_len = (size_t)(slash - wpath) + 1;
    const wchar_t exe_name[] = L"cfjit.exe";
    if (dir_len + (sizeof(exe_name) / sizeof(exe_name[0])) >= 32768)
        return -1;
    memcpy(wpath + dir_len, exe_name, sizeof(exe_name));
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wpath, -1, out_utf8, cap, NULL, NULL) > 0 ? 0 : -1;
}

static int64_t run_isolated_via_worker(cfjit_ctx ctx, const void *data, int64_t n,
                                       const char *name, const int64_t *args,
                                       int64_t argc, int64_t *out, int is_void,
                                       char *err, int64_t errn) {
    (void)ctx;
    char exe[4096];
    if (cfjit_win_find_worker_exe(exe, sizeof(exe)) != 0) {
        set_err(err, errn, "cannot locate cfjit.exe beside cfjit.dll");
        return -6;
    }
    return cfjit_win_invoke_worker(exe, data, n, name, args, argc, out, is_void,
                                   CFJIT_WORKER, 0, 0, NULL, 0, err, errn);
}

int64_t cfjit_run_i64_isolated(cfjit_ctx ctx, const void *data, int64_t n,
                               const char *name, int64_t arg, int64_t *out,
                               char *err, int64_t errn) {
    return run_isolated_via_worker(ctx, data, n, name, &arg, 1, out, 0, err, errn);
}

int64_t cfjit_run_i64v_isolated(cfjit_ctx ctx, const void *data, int64_t n,
                                const char *name, const int64_t *args,
                                int64_t argc, int64_t *out, char *err, int64_t errn) {
    return run_isolated_via_worker(ctx, data, n, name, args, argc, out, 0, err, errn);
}

int64_t cfjit_run_void_isolated(cfjit_ctx ctx, const void *data, int64_t n,
                                const char *name, const int64_t *args,
                                int64_t argc, char *err, int64_t errn) {
    return run_isolated_via_worker(ctx, data, n, name, args, argc, NULL, 1, err, errn);
}
