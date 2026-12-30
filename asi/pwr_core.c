/* pwr_core.c - Planar Water Reflections: what this mod adds to the game. The work every mod has to do (log, settings file, places in
 * the DLL, hooks, D3D11 state) is code shared by all my KCD1 mods (kcd_*.h). The feature, one file per subject:
 *   pwr_settings.h  the .ini and the console variables w_*        pwr_blend.h   the mirror's matrix, height tag, fading, fog fix
 *   pwr_surface.h   the water surface asks for its mirror         pwr_draw.h    drawing the mirror, and when to leave it out
 *   pwr_select.h    which water gets the mirror of this frame     pwr_shader.h  the game gets the mod's water shader
 *   pwr_clip.h      the cut at the water plane                    pwr_ssr.h     ray march and sky map for the water shader
 *   pwr_dev*.h      dev build only, not in the release
 * Plugin logic (KCD1 Steam 1.9.8 WHGame.dll). Reloadable: built as PWRCore.dll
 * for the dev host (pwr_host.c reloads it when the file changes), or compiled into the release .asi with -DPWR_STATIC.
 * Rule for reloading: this file keeps no pointer the game can reach; every hook goes through the host (H->hook_*),
 * state that must outlive a reload goes through H->park. Counters and "seen" tables restart on a reload.
 *  H1 water surface submit: the EF_AddEf call in the water volume render job (0x3d1106, list 8 = EFSLIST_WATER).
 *  H2 EF_Preprocess call (0xcf935a). H3 FX_DrawToRenderTarget calls. H4 RC_SetCamera entry. H5 RenderSceneReflection call.
 *  Files next to the .asi: PWRDebug.clipmode (clip test modes), PWR.cmd (console command lines, run and deleted). */
#include "pwr_hot.h"
#ifdef PWR_STATIC
void *memcpy(void *d, const void *s, size_t n); void *memset(void *d, int c, size_t n);   /* in pwr_host.c */
#else
#include "kcd_rt.h"
#define PWR_API __declspec(dllexport)
BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved) { (void)self; (void)reason; (void)reserved; return TRUE; }
#endif
#ifndef PWR_API
#define PWR_API
#endif
#ifndef PWR_BUILD
#define PWR_BUILD "?"
#endif


static const PwrHost *H; static int g_ini_logged; static volatile int g_ready;
static const WCHAR *g_dir;
static char g_line[1200]; static DWORD g_len; static CRITICAL_SECTION g_cs;
#include "kcd_log.h"
#include "kcd_log_num.h"
#include "kcd_files.h"
#include "kcd_ini.h"
#include "kcd_readable.h"

static void log_end(void) { g_line[g_len] = 0; H->log(g_line); g_len = 0; }
#define LOG(...) do { EnterCriticalSection(&g_cs); __VA_ARGS__; log_end(); LeaveCriticalSection(&g_cs); } while (0)

static BYTE *g_base; static int g_ticks;
static volatile int g_ssr = 1;   /* the ray march and the sky map for the water shader (pwr_ssr.h) */
static ULONG_PTR rva_of(const void *p) { ULONG_PTR v = (ULONG_PTR)p, b = (ULONG_PTR)g_base; return v >= b && v < b + 0x4000000 ? v - b : v; }
static ULONG_PTR vt_rva(const void *obj) { if (!obj) return 0; return rva_of(*(void *const *)obj); }
/* ---- every place in WHGame.dll is found by code patterns (addr_sig.h, made by ../tools/addr/gen_addr.py from the Steam file).
 * The table is parked: after a core reload the hooked bytes no longer match the patterns. */
#include "addr_sig.h"
#define ADDR_READABLE(p, n) readable((p), (n))
#include "addr_resolve.h"
#include "kcd_addr.h"
static DWORD *g_at;
static int is_water(const void *re) { return re && vt_rva(re) == g_at[A_WVRE]; }
static int addresses(void)
{
    g_at = (DWORD *)H->park("pwr_addr2", (A_COUNT + 1) * sizeof(DWORD)); if (!g_at) return 0;
    if (g_at[A_COUNT] == A_COUNT) return 1;
    if (!addr_find_all(g_base, g_at, 1, NULL, 0)) return 0;
    g_at[A_COUNT] = A_COUNT; return 1;
}

#include "pwr_surface.h"
#include "pwr_settings.h"
#include "pwr_visible.h"
#include "pwr_select.h"
#include "pwr_draw_target.h"
#ifndef PWR_STATIC
#include "pwr_dev_save.h"
#endif
#include "pwr_clip.h"
#include "pwr_blend.h"
#include "pwr_shader.h"
#include "pwr_draw.h"
#ifndef PWR_STATIC
#include "pwr_dev.h"
#endif
#include "pwr_ssr.h"

static const BYTE ADDEF_ORIG[7] = { 0x41, 0xff, 0x92, 0xc0, 0x04, 0x00, 0x00 };
static const BYTE D2RT_SITES[5] = { A_D2RT0, A_D2RT1, A_D2RT2, A_D2RT3, A_D2RT4 };
static const char *const D2RT_NAMES[5] = { "d2rt0", "d2rt1", "d2rt2", "d2rt3", "d2rt4" };
#define RVA_PRE_SITE g_at[A_PRECALL]
#define RVA_PRE      g_at[A_PRE]
#define RVA_D2RT     g_at[A_D2RT]
/* E8 rel32 call site: the expected original bytes, built from the known target */
static void call_bytes(BYTE *o, ULONG_PTR site, ULONG_PTR target) { INT32 r = (INT32)(target - (site + 5)); o[0] = 0xE8; memcpy(o + 1, &r, 4); }
PWR_API void pwr_core_tick(void)   /* host thread, every 200 ms */
{
    if (!g_ready) return;
    crc_fix();
    g_ticks++; g_ticks_pub = g_ticks;
    if (g_ticks % 25 == 0) g_cvar_due |= 2;   /* re-applied every 5 s: a graphics preset change resets them */
#ifndef PWR_STATIC
    dev_tick();
#endif
}
PWR_API void pwr_core_shutdown(void)
{
    g_ready = 0;
#ifndef PWR_STATIC
    dev_shutdown();
#endif
}
PWR_API int pwr_core_init(const PwrHost *host)
{
    static const BYTE RSR_PREFIX[5] = { 0x8b, 0xd7, 0x49, 0x8b, 0xce };   /* mov edx,edi / mov rcx,r14 (the bytes the call replaces) */
    int i, ok = 1, redirect; LARGE_INTEGER f; BYTE cb[5];
    if (host->abi != PWR_ABI) return 0;
    H = host; g_base = host->base; g_dir = host->dir;
    InitializeCriticalSection(&g_cs);
    QueryPerformanceFrequency(&f); g_qpf = f.QuadPart;
    if (!addresses()) return 0;
    ini_poll();   /* before the hooks: the game's threads read the settings from then on */
    g_bq = (BlendCmd *)H->park("pwr_blendq", 64 * sizeof(BlendCmd));
    LOG(log_s("PWR core build " PWR_BUILD " (generation "); log_i(host->generation); log_s("), WHGame.dll at "); log_x((ULONG_PTR)g_base));
    g_pre_orig = (PFN_Pre)(void *)(g_base + RVA_PRE); g_d2rt = (PFN_D2RT)(void *)(g_base + RVA_D2RT);
    if (!H->hook_call("addef", g_at[A_ADDEF], ADDEF_ORIG, 7, (void *)my_addef, NULL, 0)) { LOG(log_s("addef hook failed")); ok = 0; }
    call_bytes(cb, RVA_PRE_SITE, RVA_PRE);
#ifndef PWR_TEST_NO_PRE
    if (!H->hook_call("pre", RVA_PRE_SITE, cb, 5, (void *)my_pre, NULL, 0)) { LOG(log_s("preprocess hook failed")); ok = 0; }
#else
    (void)my_pre;
#endif
    for (i = 0; i < 5; i++) { call_bytes(cb, g_at[D2RT_SITES[i]], RVA_D2RT); if (!H->hook_call(D2RT_NAMES[i], g_at[D2RT_SITES[i]], cb, 5, (void *)my_d2rt, NULL, 0)) { LOG(log_s("d2rt hook failed: "); log_x(g_at[D2RT_SITES[i]])); ok = 0; } }
    if (!H->hook_entry("setcam", RVA_SETCAM, SETCAM_ORIG, 8, (void *)my_setcam, (void **)&g_setcam_tramp)) { LOG(log_s("setcam hook failed: clip fix off")); ok = 0; }
    if (!H->hook_call("rsr", RVA_RSR_SITE, RSR_ORIG, 8, (void *)my_rsr, RSR_PREFIX, 5)) { LOG(log_s("reflection call hook failed: clip bake off")); ok = 0; }
    if (!H->hook_entry("envm", g_at[A_ENVM], ENVM_ORIG, 5, (void *)my_envm, (void **)&g_envm_tramp)) { LOG(log_s("env matrix hook failed")); ok = 0; }
    if (!g_bq) ok = 0;
    redirect = mod_pak_there() || file_there(L"..\\..\\Data\\Shaders\\HWScripts\\CryFX\\WaterVolumePWR.cfx");
    if (!redirect) LOG(log_s("PlanarWaterReflections.pak is in no folder under Mods: the water keeps the game's own reflections"));
    if (!H->hook_entry("forname", RVA_FORNAME, FORNAME_ORIG, 5, (void *)my_forname, (void **)&g_forname_tramp)) { LOG(log_s("shader name hook failed")); ok = 0; }
    call_bytes(cb, g_at[A_PUSHW], g_at[A_PUSHRT]);
    if (!H->hook_call("waterpush", g_at[A_PUSHW], cb, 5, (void *)my_waterpush, NULL, 0)) { LOG(log_s("water reflection pass hook failed: fog colour instead of screen reflections")); }
#ifndef PWR_STATIC
    dev_hooks();
#endif
    g_redirect = redirect && ok;   /* last: the mod's shader needs every one of the hooks; without it the game never asks for the mirror */
    crc_fix();
    LOG(log_s(ok ? "hooks installed" : "some hooks failed (unsupported build?): the water keeps the game's own reflections"));
    g_ready = 1;
    return 1;
}
