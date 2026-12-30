/* pwr_host.c - the permanent part of the Planar Water Reflections plugin (KCD1 Steam 1.9.8 WHGame.dll).
 * The work every mod has to do, shared by all my KCD1 mods (kcd_*.h): start, log, second-copy check, hooks. Own part: the core reloader (dev build).
 *   dev build      PWRDebug.asi = this file; the logic is PWRCore.dll next to it. The file is polled every 200 ms; when it
 *                  changed and is stable, it is copied to PWRCore.hot<pid>.<n>.dll (so the original is never locked and can
 *                  be overwritten by scp), loaded, and its init re-points every stub. Old cores stay loaded (a thread may
 *                  still be inside one; a few 10 KB each, dev only). Hooks a new core no longer asks for are removed.
 *   -DPWR_STATIC   release: pwr_core.c is compiled in, no reloading.
 * Log: PWRDebug.log next to the .asi (recreated per game start). */
#include "pwr_hot.h"

#include "kcd_rt.h"
#include "kcd_files.h"
#include "kcd_plugin.h"

static WCHAR g_dir[MAX_PATH + 8], g_log_path[MAX_PATH + 40];
static int g_log_open; static CRITICAL_SECTION g_log_cs;
static char g_line[1400]; static DWORD g_len;
#include "kcd_log.h"
#include "kcd_log_file.h"
#define HLOG(...) do { EnterCriticalSection(&g_log_cs); __VA_ARGS__; log_end(); LeaveCriticalSection(&g_log_cs); } while (0)
static void host_log(const char *line) { HLOG(log_s(line)); }
#define KCD_HOOK_DIFFERS(name, rva) HLOG(log_s("host: hook "); log_s(name); log_s(": bytes at "); log_x(rva); log_s(" differ from the expected original, not installed"))
#include "kcd_hook.h"
static BYTE *g_base;

static struct { char name[28]; void *p; } g_park[32]; static int g_npark;
static void *h_park(const char *name, SIZE_T size)
{
    int i; void *p = NULL;
    EnterCriticalSection(&kcd_hook_cs);
    for (i = 0; i < g_npark; i++) if (kcd_name_is(g_park[i].name, name)) { p = g_park[i].p; break; }
    if (!p && g_npark < 32 && (p = VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE))) {
        for (i = 0; name[i] && i < 27; i++) g_park[g_npark].name[i] = name[i];
        g_park[g_npark++].p = p;
    }
    LeaveCriticalSection(&kcd_hook_cs);
    return p;
}

static PwrHost g_host;
typedef int (*PFN_Init)(const PwrHost *); typedef void (*PFN_Void)(void);
static PFN_Void g_tick, g_shutdown;

#ifndef PWR_STATIC
static void wnum(WCHAR *d, ULONG v) { WCHAR t[12]; int i = 0; while (*d) d++; do { t[i++] = (WCHAR)(L'0' + v % 10); v /= 10; } while (v); while (i) *d++ = t[--i]; *d = 0; }
static int file_sig(const WCHAR *p, FILETIME *ft, DWORD *size)
{
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(p, GetFileExInfoStandard, &a)) return 0;
    *ft = a.ftLastWriteTime; *size = a.nFileSizeLow; return 1;
}
static int g_loads;
static void core_load(const WCHAR *src, const char *why)
{
    WCHAR dst[MAX_PATH + 64]; HMODULE m; PFN_Init init; PFN_Void tick, shut; LARGE_INTEGER t0, t1, f; int swept;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
    wcpy(dst, g_dir, L"PWRCore.hot"); wnum(dst, GetCurrentProcessId()); wcpy(dst + lstrlenW(dst), L".", L""); wnum(dst, (ULONG)g_loads); wcpy(dst + lstrlenW(dst), L".dll", L"");
    if (!CopyFileW(src, dst, FALSE)) { DWORD e = GetLastError(); HLOG(log_s("host: reload REFUSED: cannot copy the core file, error "); log_u(e)); return; }
    m = LoadLibraryW(dst);
    if (!m) { DWORD e = GetLastError(); HLOG(log_s("host: reload REFUSED: core does not load, error "); log_u(e)); return; }
    init = (PFN_Init)(void *)GetProcAddress(m, "pwr_core_init"); tick = (PFN_Void)(void *)GetProcAddress(m, "pwr_core_tick"); shut = (PFN_Void)(void *)GetProcAddress(m, "pwr_core_shutdown");
    if (!init || !tick || !shut) { host_log("host: reload REFUSED: core has no pwr_core_init/tick/shutdown"); FreeLibrary(m); return; }
    if (g_shutdown) g_shutdown();
    g_host.generation = g_loads; kcd_hook_gen++;
    if (!init(&g_host)) {                             /* the old core's hooks are still in place and its code is still loaded */
        kcd_hook_gen--; host_log("host: reload REFUSED by the new core's init; the previous core keeps running");
        return;
    }
    swept = kcd_hooks_sweep(); g_tick = tick; g_shutdown = shut; g_loads++;
    QueryPerformanceCounter(&t1);
    HLOG(log_s("host: core #"); log_u((ULONGLONG)(g_loads - 1)); log_s(" loaded ("); log_s(why); log_s(") in "); log_u((ULONGLONG)((t1.QuadPart - t0.QuadPart) * 1000000 / f.QuadPart)); log_s(" us"));
    HLOG(log_s("host: "); log_u((ULONGLONG)kcd_hooks_live()); log_s(" hooks live, "); log_u((ULONGLONG)swept); log_s(" removed"));
}
static void old_copies_delete(void)
{
    WCHAR pat[MAX_PATH + 64], p[MAX_PATH + 300]; WIN32_FIND_DATAW fd; HANDLE h;
    wcpy(pat, g_dir, L"PWRCore.hot*.dll");
    h = FindFirstFileW(pat, &fd); if (h == INVALID_HANDLE_VALUE) return;
    do { wcpy(p, g_dir, fd.cFileName); DeleteFileW(p); } while (FindNextFileW(h, &fd));
    FindClose(h);
}
#endif

static DWORD WINAPI worker(LPVOID arg)
{
    int i;
    (void)arg;
    for (i = 0; i < 600 && !(g_base = (BYTE *)GetModuleHandleW(L"WHGame.dll")); i++) Sleep(100);
    if (!g_base) { host_log("host: WHGame.dll not loaded after 60 s"); return 0; }
    if (!kcd_hooks_open(g_base, g_base + 0x1000000)) { host_log("host: no memory near WHGame.dll"); return 0; }
    g_host.abi = PWR_ABI; g_host.base = g_base; g_host.dir = g_dir; g_host.log = host_log; g_host.park = h_park;
    g_host.hook_call = kcd_hook_call; g_host.hook_entry = kcd_hook_entry; g_host.patch = kcd_patch;
#ifdef PWR_STATIC
    kcd_hook_gen = 1;
    if (pwr_core_init(&g_host)) { g_tick = pwr_core_tick; g_shutdown = pwr_core_shutdown; }
    for (;;) { Sleep(200); if (g_tick) g_tick(); }
#else
    {
        WCHAR core[MAX_PATH + 40]; FILETIME ft, cur_ft, seen_ft; DWORD sz, cur_sz = 0, seen_sz = 0; int stable = 0, have = 0;
        memset(&cur_ft, 0, sizeof cur_ft); memset(&seen_ft, 0, sizeof seen_ft);
        old_copies_delete();
        wcpy(core, g_dir, L"PWRCore.dll");
        for (;;) {
            if (file_sig(core, &ft, &sz) && sz) {
                if (!have || CompareFileTime(&ft, &seen_ft) || sz != seen_sz) { seen_ft = ft; seen_sz = sz; stable = 0; have = 1; }
                else if (stable < 3) stable++;
                if (stable == 2 && (CompareFileTime(&ft, &cur_ft) || sz != cur_sz)) {   /* unchanged for 2 polls and not the loaded one */
                    HANDLE h = CreateFileW(core, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);   /* exclusive open = the writer is done */
                    if (h == INVALID_HANDLE_VALUE) stable = 1;
                    else { CloseHandle(h); cur_ft = ft; cur_sz = sz; core_load(core, g_loads ? "core file changed" : "start"); }
                }
            }
            Sleep(200);
            if (g_tick) g_tick();
        }
    }
#endif
    return 0;
}
BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        HANDLE th; const WCHAR *b =
#ifdef PWR_STATIC
            L"PlanarWaterReflections.log";
#else
            L"PWRDebug.log";
#endif
        DisableThreadLibraryCalls(self);
        plugin_pin((void *)worker);
        InitializeCriticalSection(&g_log_cs);
        plugin_dir(self, g_dir); wcpy(g_log_path, g_dir, b);
        if (!plugin_first(L"PlanarWaterReflections")) { g_log_open = 1; host_log("another copy of this plugin is already loaded, this one does nothing. Delete one of them."); return TRUE; }
#ifdef PWR_STATIC
        host_log("PWR host (static build)");
#else
        host_log("PWR host (dev, hot reload: PWRCore.dll is reloaded when the file changes)");
#endif
        th = CreateThread(NULL, 0, worker, NULL, 0, NULL); if (th) CloseHandle(th);
    }
    return TRUE;
}
