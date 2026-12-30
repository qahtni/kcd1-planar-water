/* PWRDebug.asi - debug-only logger for the Planar Water Reflections work (KCD1 Steam 1.9.8 WHGame.dll). Changes nothing
 * in the game, only logs to PWRDebug.log next to the .asi:
 *  H1 water surface submit: the EF_AddEf call in the water volume render job (0x3d1106, list 8 = EFSLIST_WATER).
 *     Logs each new (element vtable, shader, technique, m_nPreprocessFlags) once. FB_PREPROCESS = 0x40,
 *     FSPR_SCANTEXWATER = 0x4000000.
 *  H2 EF_Preprocess call (0xcf935a): is the preprocess list ever processed, and which items are in it.
 *  H3 FX_DrawToRenderTarget calls (3 sites in EF_Preprocess, 2 in the PreDraw path): pRT fields, type, return, time.
 *  Every 10 s: a counter line. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

void *memcpy(void *d, const void *s, size_t n) { BYTE *a = d; const BYTE *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, size_t n) { BYTE *a = d; while (n--) *a++ = (BYTE)c; return d; }
static int same(const BYTE *a, const BYTE *b, SIZE_T n) { while (n--) if (*a++ != *b++) return 0; return 1; }

static WCHAR g_dir[MAX_PATH + 8], g_log_path[MAX_PATH + 32];
static int g_log_open; static char g_line[1200]; static DWORD g_len; static CRITICAL_SECTION g_cs;
static void log_s(const char *s) { while (*s && g_len < sizeof g_line - 2) g_line[g_len++] = *s++; }
static void log_u(ULONGLONG v) { char t[24]; int i = 0; do { t[i++] = (char)('0' + v % 10); v /= 10; } while (v); while (i && g_len < sizeof g_line - 2) g_line[g_len++] = t[--i]; }
static void log_i(int v) { if (v < 0) { log_s("-"); v = -v; } log_u((ULONGLONG)v); }
static void log_x(ULONG_PTR v) { char t[16]; int i = 0; do { t[i++] = "0123456789abcdef"[v & 15]; v >>= 4; } while (v); log_s("0x"); while (i && g_len < sizeof g_line - 2) g_line[g_len++] = t[--i]; }
static void log_end(void)
{
    HANDLE h; DWORD w;
    g_line[g_len++] = '\r'; g_line[g_len++] = '\n';
    h = CreateFileW(g_log_path, GENERIC_WRITE, FILE_SHARE_READ, NULL, g_log_open ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) { g_log_open = 1; SetFilePointer(h, 0, NULL, FILE_END); WriteFile(h, g_line, g_len, &w, NULL); CloseHandle(h); }
    g_len = 0;
}
#define LOG(...) do { EnterCriticalSection(&g_cs); __VA_ARGS__; log_end(); LeaveCriticalSection(&g_cs); } while (0)

static BYTE *g_base;
static BYTE *g_stubs;   /* one page near WHGame.dll, 16-byte jump stubs */
static int g_nstub;
static BYTE *rel32(BYTE *at) { INT32 r; memcpy(&r, at, 4); return at + 4 + r; }
static void put32(BYTE *p, INT64 v) { p[0] = (BYTE)v; p[1] = (BYTE)(v >> 8); p[2] = (BYTE)(v >> 16); p[3] = (BYTE)(v >> 24); }
static BYTE *alloc_near(const BYTE *target)
{
    SYSTEM_INFO si; MEMORY_BASIC_INFORMATION mbi; ULONG_PTR gran, t = (ULONG_PTR)target, p; int guard; BYTE *r;
    GetSystemInfo(&si); gran = si.dwAllocationGranularity;
    for (p = (t & ~(gran - 1)) - gran, guard = 0; p > t - 0x70000000u && guard < 100000; guard++) {
        if (!VirtualQuery((void *)p, &mbi, sizeof mbi)) break;
        if (mbi.State == MEM_FREE) { r = VirtualAlloc((void *)p, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); if (r) return r; p -= gran; }
        else { ULONG_PTR ab = (ULONG_PTR)mbi.AllocationBase; p = ((ab && ab < p ? ab : p) - gran) & ~(gran - 1); }
    }
    return NULL;
}
static BYTE *stub_to(void *fn) { BYTE *s = g_stubs + 16 * g_nstub++; s[0] = 0xFF; s[1] = 0x25; put32(s + 2, 0); *(void **)(s + 6) = fn; return s; }
/* point the call at site (E8 rel32, or a 7-byte indirect call replaced by E8 rel32 + 2 nops) to a stub that jumps to fn */
static int patch_call(ULONG_PTR rva, int len, void *fn)
{
    BYTE *site = g_base + rva, buf[8], *stub = stub_to(fn); DWORD old, tmp; int i;
    buf[0] = 0xE8; put32(buf + 1, (INT64)(ULONG_PTR)stub - (INT64)(ULONG_PTR)(site + 5));
    for (i = 5; i < len; i++) buf[i] = 0x90;
    if (!VirtualProtect(site, (SIZE_T)len, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(site, buf, (SIZE_T)len); VirtualProtect(site, (SIZE_T)len, old, &tmp); FlushInstructionCache(GetCurrentProcess(), site, (SIZE_T)len);
    return 1;
}
static ULONG_PTR rva_of(const void *p) { ULONG_PTR v = (ULONG_PTR)p, b = (ULONG_PTR)g_base; return v >= b && v < b + 0x4000000 ? v - b : v; }
static ULONG_PTR vt_rva(const void *obj) { if (!obj) return 0; return rva_of(*(void *const *)obj); }
static int readable(const void *p, SIZE_T n)
{
    MEMORY_BASIC_INFORMATION mbi;
    if ((ULONG_PTR)p < 0x10000) return 0;
    if (!VirtualQuery(p, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
    return (ULONG_PTR)p + n <= (ULONG_PTR)mbi.BaseAddress + mbi.RegionSize;
}
/* the first 2 strings that pointers in the first 0x180 bytes of obj point to (shader name guess) */
static void log_names(const void *obj)
{
    int off, hits = 0;
    if (!readable(obj, 0x180)) return;
    for (off = 8; off < 0x180 && hits < 2; off += 8) {
        const char *s = *(const char *const *)((const BYTE *)obj + off); int n = 0;
        if (!readable(s, 64)) continue;
        while (n < 63 && s[n] >= 32 && s[n] < 127) n++;
        if (n >= 4 && s[n] == 0 && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z'))) { log_s(" name+"); log_x((ULONG_PTR)off); log_s("='"); log_s(s); log_s("'"); hits++; }
    }
}

/* technique of the item: ((SShaderTechnique**)shader[+0x50])[max(tech,0)]; tech +0x24 m_nPreprocessFlags (ORed by
 * mfUpdatePreprocessFlags 0x20389bc from the compiled instances' samplers), +0x48/+0x50 m_RTargets ptr/count;
 * resources (item +8) +0xf0/+0xf8 m_RTargets. FORCE: copy the technique's FSPR bits + FB_PREPROCESS (0x40) into the item. */
#define FORCE 1
static struct { DWORD pf, tf, nrt, nres; } g_last;
static void tech_check(void *shader, BYTE *sh, int tech)
{
    BYTE **techs, *t, *res; DWORD pf = *(DWORD *)(sh + 0x14), tf = 0, nrt = 0, nres = 0;
    if (!readable((BYTE *)shader + 0x50, 8)) return;
    techs = *(BYTE ***)((BYTE *)shader + 0x50);
    if (!readable(techs + (tech < 0 ? 0 : tech), 8)) return;
    t = techs[tech < 0 ? 0 : tech];
    if (!readable(t, 0x58)) return;
    tf = *(DWORD *)(t + 0x24); nrt = *(DWORD *)(t + 0x50);
    res = *(BYTE **)(sh + 8);
    if (res && readable(res + 0xf0, 0x10)) nres = *(DWORD *)(res + 0xf8);
    if (pf != g_last.pf || tf != g_last.tf || nrt != g_last.nrt || nres != g_last.nres) {
        EnterCriticalSection(&g_cs);
        g_last.pf = pf; g_last.tf = tf; g_last.nrt = nrt; g_last.nres = nres;
        log_s("tech "); log_x((ULONG_PTR)t); log_s(" techFlags "); log_x(tf); log_s(" techRTs "); log_u(nrt);
        if (nrt && readable(*(BYTE ***)(t + 0x48), 8)) { BYTE *rt = **(BYTE ***)(t + 0x48);
            if (readable(rt, 0x70)) { log_s(" rt0 order "); log_i(*(int *)(rt + 0xc)); log_s(" procFl "); log_x(*(DWORD *)(rt + 0x10)); log_s(" pool "); log_i(*(int *)(rt + 0x2c));
                log_s(" upd "); log_i(*(int *)(rt + 0x30)); log_s(" flags "); log_x(*(DWORD *)(rt + 0x60)); } }
        log_s(" resRTs "); log_u(nres); log_s(" itemFlags "); log_x(pf); log_s(FORCE ? " (force on)" : ""); log_end();
        LeaveCriticalSection(&g_cs);
    }
    if (FORCE && (tf & 0xfff00000u) && (pf & ((tf & 0xfff00000u) | 0x40)) != ((tf & 0xfff00000u) | 0x40)) *(DWORD *)(sh + 0x14) = pf | (tf & 0xfff00000u) | 0x40;
}

/* ---- H1: water surface EF_AddEf (virtual CD3D9Renderer slot 0x4c0) ---- */
typedef void (*PFN_AddEf)(void *self, void *re, BYTE *sh, void *obj, void *pass, int nList, int nAW, void *sorter);
static volatile LONG g_addef_n;
static struct { ULONG_PTR vt; void *shader; int tech; DWORD pf; } g_seen1[32]; static int g_nseen1;
static void my_addef(void *self, void *re, BYTE *sh, void *obj, void *pass, int nList, int nAW, void *sorter)
{
    PFN_AddEf orig = (PFN_AddEf)(*(void ***)self)[0x4c0 / 8];
    void *shader = *(void **)sh; int tech = *(int *)(sh + 0x10); DWORD pf = *(DWORD *)(sh + 0x14); ULONG_PTR vt = vt_rva(re); int i, n;
    InterlockedIncrement(&g_addef_n);
    tech_check(shader, sh, tech);
    EnterCriticalSection(&g_cs);
    for (i = 0, n = g_nseen1; i < n; i++) if (g_seen1[i].vt == vt && g_seen1[i].shader == shader && g_seen1[i].tech == tech && g_seen1[i].pf == pf) break;
    if (i == n && n < 32) {
        g_seen1[n].vt = vt; g_seen1[n].shader = shader; g_seen1[n].tech = tech; g_seen1[n].pf = pf; g_nseen1 = n + 1;
        log_s("surface AddEf: re vt "); log_x(vt); log_s(" shader "); log_x((ULONG_PTR)shader); log_s(" shader vt "); log_x(vt_rva(shader));
        log_s(" tech "); log_i(tech); log_s(" preprocFlags "); log_x(pf); log_s(" nList "); log_i(nList); log_s(" nAW "); log_i(nAW);
        log_s(" obj "); log_x((ULONG_PTR)obj); if (shader) log_names(shader); log_end();
    }
    LeaveCriticalSection(&g_cs);
    orig(self, re, sh, obj, pass, nList, nAW, sorter);
}

/* ---- H2: EF_Preprocess(this, items, nums, nume, pRenderFunc, x) ---- */
typedef int (*PFN_Pre)(void *self, BYTE *items, unsigned nums, unsigned nume, void *func, void *x);
static PFN_Pre g_pre_orig; static volatile LONG g_pre_n, g_pre_items;
static struct { ULONG_PTR vt; DWORD bf; } g_seen2[32]; static int g_nseen2;
static int my_pre(void *self, BYTE *items, unsigned nums, unsigned nume, void *func, void *x)
{
    unsigned i; int j, n, r;
    InterlockedIncrement(&g_pre_n); InterlockedExchangeAdd(&g_pre_items, (LONG)(nume - nums));
    EnterCriticalSection(&g_cs);
    for (i = nums; i < nume && i < nums + 64; i++) {
        BYTE *it = items + 0x30 * (SIZE_T)i; void *re = *(void **)(it + 0x18); DWORD bf = *(DWORD *)(it + 0x20); ULONG_PTR vt = vt_rva(re);
        for (j = 0, n = g_nseen2; j < n; j++) if (g_seen2[j].vt == vt && g_seen2[j].bf == bf) break;
        if (j == n && n < 32) {
            ULONGLONG sv = *(ULONGLONG *)it;
            g_seen2[n].vt = vt; g_seen2[n].bf = bf; g_nseen2 = n + 1;
            log_s("preprocess item: re vt "); log_x(vt); log_s(" batchFlags "); log_x(bf); log_s(" sort "); log_x((ULONG_PTR)sv);
            log_s(" obj "); log_x((ULONG_PTR)*(void **)(it + 8)); log_s(" (call "); log_u((ULONGLONG)g_pre_n); log_s(", items "); log_u(nume - nums);
            log_s(", func "); log_x(rva_of(func)); log_s(")"); log_end();
        }
    }
    LeaveCriticalSection(&g_cs);
    r = g_pre_orig(self, items, nums, nume, func, x);
    return r;
}

/* ---- H3: FX_DrawToRenderTarget(this, pShader, pRes, pObj, pTech, pRT, nPreprType, pRE) ---- */
typedef char (*PFN_D2RT)(void *self, void *shader, void *res, void *obj, void *tech, BYTE *rt, int type, void *re);
static PFN_D2RT g_d2rt; static volatile LONG g_d2rt_n, g_d2rt_true, g_d2rt_slow; static LONGLONG g_qpf; static volatile LONGLONG g_d2rt_us, g_d2rt_max;
static struct { ULONG_PTR site; BYTE *rt; int type; DWORD fl; char ret; int slow; } g_seen3[48]; static int g_nseen3;
/* Engine bug (PlaneReflected + pooled target): FX_DrawToRenderTarget creates the pool slot's SDynTexture (0x201d407) but
 * reads its CTexture (+0x98) before anything creates it, then calls Tex->GetWidth() at 0x201e499 -> null crash on the
 * first call. Fix before each PlaneReflected call: slot m_pTex missing -> run this one call without the mirror camera
 * (creates m_pTex); m_pTex without texture -> SDynTexture::Update(w, h) (vt+0x60, as the engine does at 0x201d600).
 * s_CustomRT_2D: base ptr 0x35c6ba0, count 0x35c6ba8, stride 0x108, m_pTex +0x18. r_WaterReflectionsQuality 0x378f2cc. */
typedef void (*PFN_DynUpd)(void *dt, int w, int h);
typedef int (*PFN_Dim)(void *self);
static volatile LONG g_fix_nocam, g_fix_upd;
static int env_prepare(void *self, BYTE *rt)
{
    DWORD fl; int pool, cnt; BYTE *arr, *dt;
    if (!rt) return 0;
    fl = *(DWORD *)(rt + 0x60); pool = *(int *)(rt + 0x2c);
    if (pool < 0 || !(fl & 0x80)) return 0;
    arr = *(BYTE **)(g_base + 0x35c6ba0); cnt = *(int *)(g_base + 0x35c6ba8);
    if (!arr || pool >= cnt) return 0;
    dt = *(BYTE **)(arr + 0x108 * (SIZE_T)pool + 0x18);
    if (!dt) {
        *(DWORD *)(rt + 0x60) = fl & ~0x80u;
        if (InterlockedIncrement(&g_fix_nocam) <= 3) LOG(log_s("fix: pool slot "); log_i(pool); log_s(" has no texture object yet: this call without the mirror camera"));
        return 1;
    }
    if (!*(void **)(dt + 0x98)) {
        void **rvt = *(void ***)self; int W = ((PFN_Dim)rvt[0x230 / 8])(self), H = ((PFN_Dim)rvt[0x228 / 8])(self);
        float sc = *(int *)(g_base + 0x378f2cc) == 5 ? 0.5f : 0.25f; int w = (int)((float)W * sc), h = (int)((float)H * sc);
        ((PFN_DynUpd)(*(void ***)dt)[0x60 / 8])(dt, w, h);
        if (InterlockedIncrement(&g_fix_upd) <= 3) LOG(log_s("fix: pool slot "); log_i(pool); log_s(" texture created by Update("); log_i(w); log_s(","); log_i(h); log_s(") -> "); log_x((ULONG_PTR)*(void **)(dt + 0x98)));
        if (!*(void **)(dt + 0x98)) { *(DWORD *)(rt + 0x60) = fl & ~0x80u; return 1; }
    }
    return 0;
}
/* ---- H4: CRenderThread::RC_SetCamera (0x2dfda4). It bakes the oblique water-plane clip into the camera command only when
 * RBPF_OBLIQUE_FRUSTUM_CLIPPING (1<<30) is set, then clears the flag (btr at 0xbd6603). FX_DrawToRenderTarget sets the flag
 * once before RenderSceneReflection; any later camera set in the same reflection pass goes out unclipped, so geometry under
 * the water (submerged brushes) lands in the mirror. Fix: while a mirror render runs on this thread and the clip plane is
 * active (TI+0x4f10) with RBPF_MIRRORCAMERA and not RBPF_SHADOWGEN, set the flag again before each camera set.
 * Renderer = *(0x3786ba0), TI = renderer + 0x338 * this->m_nCurThreadFill (+0x44), m_PersFlags at TI+0x4bf0.
 * The file PWRDebug.noclipfix next to the .asi turns the re-arm off (checked every 10 s). */
#define RVA_SETCAM 0x2dfda4u
static const BYTE SETCAM_ORIG[8] = { 0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x08, 0x57 };
typedef void (*PFN_SetCam)(BYTE *rt);
static PFN_SetCam g_setcam_tramp; static volatile int g_clipmode = 1, g_diag = 1; static volatile float g_wh, g_ca = 1, g_cb = 0, g_cc = 0;
static DWORD g_mirror_tid; static int g_win_calls, g_win_rearm, g_win_clip;
static volatile LONG g_cam_wins, g_cam_calls, g_cam_rearm;
static struct { int calls, rearm, clip; } g_seen4[24]; static int g_nseen4;
static void my_setcam(BYTE *rt)
{
    if (g_mirror_tid && GetCurrentThreadId() == g_mirror_tid) {
        BYTE *rd = *(BYTE **)(g_base + 0x3786ba0); int ti = *(int *)(rt + 0x44);
        if (rd && ti >= 0 && ti < 2) {
            BYTE *t = rd + (SIZE_T)ti * 0x338; DWORD *pf = (DWORD *)(t + 0x4bf0);
            g_win_calls++;
            if (t[0x4f10] && (*pf & 0x20000) && !(*pf & 0x100000)) {
                g_win_clip++;
                if (!(*pf & 0x40000000)) g_win_rearm++;
            }
        }
    }
    g_setcam_tramp(rt);
}
static int hook_entry(ULONG_PTR rva, const BYTE *orig, int len, void *fn, void **tramp)
{
    BYTE *site = g_base + rva, *tr = g_stubs + 16 * g_nstub, buf[8], *stub; DWORD old, tmp; int i;
    g_nstub += 2;                                         /* trampoline: original bytes + jmp [rip] back (len + 14 <= 32) */
    memcpy(tr, orig, (SIZE_T)len); tr[len] = 0xFF; tr[len + 1] = 0x25; put32(tr + len + 2, 0); *(void **)(tr + len + 6) = site + len;
    stub = stub_to(fn);
    buf[0] = 0xE9; put32(buf + 1, (INT64)(ULONG_PTR)stub - (INT64)(ULONG_PTR)(site + 5)); for (i = 5; i < len; i++) buf[i] = 0x90;
    if (!VirtualProtect(site, (SIZE_T)len, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(site, buf, (SIZE_T)len); VirtualProtect(site, (SIZE_T)len, old, &tmp); FlushInstructionCache(GetCurrentProcess(), site, (SIZE_T)len);
    *tramp = tr; return 1;
}

/* ---- H5: the RenderSceneReflection call in FX_DrawToRenderTarget (0x201eced: mov edx,edi / mov rcx,r14 / call [rbx+0x18]).
 * Measured with H4: no camera is set between the oblique flag going up (0x201e767) and this call, so the water-plane clip
 * is never baked and submerged geometry draws into the mirror. Fix: send the (mirror) camera once more right here with the
 * flag on: RC_SetCamera bakes the oblique projection (z' = plane . clip pos) and clears the flag; flag restored after.
 * With reverse depth (RBPF_REVERSE_DEPTH 1<<27 in the TI flags) the stock z' would invert the depth order, so the plane is
 * passed as (-n, 1-d): z' = w - plane . pos keeps the clip at the water plane and near-wins under the GREATER test. */
#define RVA_RSR_SITE 0x201ecedu
static const BYTE RSR_ORIG[8] = { 0x8b, 0xd7, 0x49, 0x8b, 0xce, 0xff, 0x53, 0x18 };
typedef void (*PFN_RSR)(void *eng, int fl, void *pi, const char *nm);
static volatile LONG g_rsr_n, g_rsr_baked, g_rsr_rev;
static void log_f(float v) { ULONGLONG ip; int fr; if (v != v) { log_s("nan"); return; } if (v < 0) { log_s("-"); v = -v; } if (v > 1e15f) { log_s("big"); return; }
    ip = (ULONGLONG)v; fr = (int)((v - (float)ip) * 10000.0f); log_u(ip); log_s("."); log_u((ULONGLONG)(fr / 1000)); log_u((ULONGLONG)(fr / 100 % 10)); log_u((ULONGLONG)(fr / 10 % 10)); log_u((ULONGLONG)(fr % 10)); }
typedef void (*PFN_GetM)(void *rd, float *m);
typedef BYTE *(*PFN_GetCam)(void *rd);
/* one-shot check of the clip plane P (TI+0x4f00) against the current (mirror) matrices: test points 20 m ahead of the camera
 * on the water (h), 1 m above and 1 m below; prints P.v and w for row-vector (v*V*Pr) and column-vector (Pr*V*v) maths */
static void clip_diag(BYTE *rd, const float *P, DWORD pf)
{
    float V[16], Pr[16], pt[3][4], h = g_wh; void **vt = *(void ***)rd; BYTE *cam = ((PFN_GetCam)vt[0x198 / 8])(rd); int k, i, j, c;
    float cx = *(float *)(cam + 0x0c), cy = *(float *)(cam + 0x1c), cz = *(float *)(cam + 0x2c), fx = *(float *)(cam + 0x04), fy = *(float *)(cam + 0x14);
    ((PFN_GetM)vt[0x2c8 / 8])(rd, V); ((PFN_GetM)vt[0x2d0 / 8])(rd, Pr);
    LOG(log_s("diag mode "); log_i(g_clipmode); log_s(" flags "); log_x(pf); log_s(" water h "); log_f(h); log_s(" cam "); log_f(cx); log_s(","); log_f(cy); log_s(","); log_f(cz);
        log_s(" fwd "); log_f(fx); log_s(","); log_f(fy); log_s(" P "); log_f(P[0]); log_s(","); log_f(P[1]); log_s(","); log_f(P[2]); log_s(","); log_f(P[3]));
    LOG(log_s("diag V "); for (i = 0; i < 16; i++) { log_f(V[i]); log_s(" "); } log_s("| Pr "); for (i = 0; i < 16; i++) { log_f(Pr[i]); log_s(" "); });
    for (k = 0; k < 3; k++) { pt[k][0] = cx + 20 * fx; pt[k][1] = cy + 20 * fy; pt[k][2] = h + (k == 1 ? 1.0f : k == 2 ? -1.0f : 0.0f); pt[k][3] = 1; }
    for (c = 0; c < 2; c++) for (k = 0; k < 3; k++) {
        float a[4], b[4], d;
        for (j = 0; j < 4; j++) { a[j] = 0; for (i = 0; i < 4; i++) a[j] += c ? V[j * 4 + i] * pt[k][i] : pt[k][i] * V[i * 4 + j]; }
        for (j = 0; j < 4; j++) { b[j] = 0; for (i = 0; i < 4; i++) b[j] += c ? Pr[j * 4 + i] * a[i] : a[i] * Pr[i * 4 + j]; }
        d = P[0] * b[0] + P[1] * b[1] + P[2] * b[2] + P[3] * b[3];
        LOG(log_s(c ? "diag col " : "diag row "); log_s(k == 0 ? "on water" : k == 1 ? "1m above" : "1m below"); log_s(": clip "); log_f(b[0]); log_s(","); log_f(b[1]); log_s(","); log_f(b[2]); log_s(","); log_f(b[3]);
            log_s(" P.v "); log_f(d); log_s(" stock z/w "); log_f(d / b[3]); log_s(" flipped z/w "); log_f((b[3] - d) / b[3]); log_s(" plain z/w "); log_f(b[2] / b[3]));
    }
}
static void my_rsr(void *eng, int fl, void *pi, const char *nm)
{
    BYTE *rd = *(BYTE **)(g_base + 0x3786ba0), *rt = rd ? *(BYTE **)(rd + 0xf40) : NULL;
    InterlockedIncrement(&g_rsr_n);
    if (rt && g_setcam_tramp) {
        int ti = *(int *)(rt + 0x44);
        if (ti >= 0 && ti < 2) {
            BYTE *t = rd + (SIZE_T)ti * 0x338; DWORD *pf = (DWORD *)(t + 0x4bf0); float *pl = (float *)(t + 0x4f00), save[4];
            if (g_diag && t[0x4f10]) { g_diag = 0; clip_diag(rd, pl, *pf); }
            if (g_clipmode && t[0x4f10] && (*pf & 0x40000000)) {
                int rev = g_clipmode >= 2 && (*pf & 0x8000000) != 0;
                float A = g_clipmode == 3 ? g_ca : -1.0f, B = g_clipmode == 3 ? g_cb : 1.0f, C = g_clipmode == 3 ? g_cc : 0.0f;
                memcpy(save, pl, 16);
                /* plane' = A*P + B*(0,0,0,1) + C*(0,0,1,0): z' = A*(P.c) + B*w + C*z */
                if (rev) { pl[0] = A * pl[0]; pl[1] = A * pl[1]; pl[2] = A * pl[2] + C; pl[3] = A * pl[3] + B; InterlockedIncrement(&g_rsr_rev); }
                g_setcam_tramp(rt);
                memcpy(pl, save, 16); *pf |= 0x40000000;
                if (InterlockedIncrement(&g_rsr_baked) == 1) LOG(log_s("clip baked into the mirror camera (plane flipped "); log_i(rev); log_s(")"));
            }
        }
    }
    ((PFN_RSR)(*(void ***)eng)[3])(eng, fl, pi, nm);
}

static char my_d2rt(void *self, void *shader, void *res, void *obj, void *tech, BYTE *rt, int type, void *re)
{
    ULONG_PTR site = rva_of(__builtin_return_address(0)) - 5; LARGE_INTEGER t0, t1; LONGLONG us; char r; int j, n, slow;
    DWORD fl0 = rt ? *(DWORD *)(rt + 0x60) : 0; int nocam = env_prepare(self, rt);
    g_win_calls = g_win_rearm = g_win_clip = 0; g_mirror_tid = GetCurrentThreadId();
    if (re && vt_rva(re) == 0x23e0490 && *(BYTE **)((BYTE *)re + 0x38)) g_wh = -*(float *)(*(BYTE **)((BYTE *)re + 0x38) + 0x50);
    QueryPerformanceCounter(&t0);
    r = g_d2rt(self, shader, res, obj, tech, rt, type, re);
    QueryPerformanceCounter(&t1);
    g_mirror_tid = 0;
    if (g_win_calls) {
        InterlockedIncrement(&g_cam_wins); InterlockedExchangeAdd(&g_cam_calls, g_win_calls); InterlockedExchangeAdd(&g_cam_rearm, g_win_rearm);
        EnterCriticalSection(&g_cs);
        for (j = 0, n = g_nseen4; j < n; j++) if (g_seen4[j].calls == g_win_calls && g_seen4[j].rearm == g_win_rearm && g_seen4[j].clip == g_win_clip) break;
        if (j == n && n < 24) { g_seen4[n].calls = g_win_calls; g_seen4[n].rearm = g_win_rearm; g_seen4[n].clip = g_win_clip; g_nseen4 = n + 1;
            log_s("mirror pass camera sets: "); log_i(g_win_calls); log_s(" (with clip plane active "); log_i(g_win_clip); log_s(", flag already cleared "); log_i(g_win_rearm);
            log_s(")"); log_end(); }
        LeaveCriticalSection(&g_cs);
    }
    if (nocam) *(DWORD *)(rt + 0x60) = fl0;
    us = (t1.QuadPart - t0.QuadPart) * 1000000 / g_qpf; slow = us > 300;
    InterlockedIncrement(&g_d2rt_n); if (r) InterlockedIncrement(&g_d2rt_true); if (slow) InterlockedIncrement(&g_d2rt_slow);
    InterlockedExchangeAdd64(&g_d2rt_us, us); if (us > g_d2rt_max) g_d2rt_max = us;
    EnterCriticalSection(&g_cs);
    for (j = 0, n = g_nseen3; j < n; j++) if (g_seen3[j].site == site && g_seen3[j].rt == rt && g_seen3[j].type == type && g_seen3[j].fl == fl0 && g_seen3[j].ret == r && g_seen3[j].slow == slow) break;
    if (j == n && n < 48) {
        g_seen3[n].site = site; g_seen3[n].rt = rt; g_seen3[n].type = type; g_seen3[n].fl = fl0; g_seen3[n].ret = r; g_seen3[n].slow = slow; g_nseen3 = n + 1;
        log_s("D2RT site "); log_x(site); log_s(" type "); log_i(type); log_s(" ret "); log_i(r); log_s(" us "); log_u((ULONGLONG)us);
        log_s(" rt "); log_x((ULONG_PTR)rt);
        if (rt) { log_s(" order "); log_i(*(int *)(rt + 0xc)); log_s(" procFl "); log_x(*(DWORD *)(rt + 0x10)); log_s(" w "); log_i(*(int *)(rt + 0x20)); log_s(" h "); log_i(*(int *)(rt + 0x24));
                  log_s(" pool "); log_i(*(int *)(rt + 0x2c)); log_s(" upd "); log_i(*(int *)(rt + 0x30)); log_s(" tgt0 "); log_x((ULONG_PTR)*(void **)(rt + 0x38));
                  log_s(" tgt1 "); log_x((ULONG_PTR)*(void **)(rt + 0x40)); log_s(" flags "); log_x(fl0); log_s("->"); log_x(*(DWORD *)(rt + 0x60)); log_s(" refSamp "); log_i(*(int *)(rt + 0x68)); }
        log_s(" re vt "); log_x(vt_rva(re)); log_s(" shader "); log_x((ULONG_PTR)shader); if (shader) log_names(shader); log_end();
    }
    LeaveCriticalSection(&g_cs);
    return r;
}

static const BYTE ADDEF_ORIG[7] = { 0x41, 0xff, 0x92, 0xc0, 0x04, 0x00, 0x00 };
static const ULONG_PTR D2RT_SITES[5] = { 0x204ba00, 0x204ba90, 0x204baea, 0xbdb940, 0xbdb996 };
#define RVA_PRE_SITE 0xcf935au
#define RVA_PRE      0x204b778u
#define RVA_D2RT     0x201d0ccu
static DWORD WINAPI worker(LPVOID arg)
{
    int i, ok = 1; LARGE_INTEGER f;
    (void)arg;
    QueryPerformanceFrequency(&f); g_qpf = f.QuadPart;
    for (i = 0; i < 600 && !(g_base = (BYTE *)GetModuleHandleW(L"WHGame.dll")); i++) Sleep(100);
    if (!g_base) { LOG(log_s("WHGame.dll not loaded after 60 s")); return 0; }
    LOG(log_s("WHGame.dll at "); log_x((ULONG_PTR)g_base));
    if (!same(g_base + 0x3d1106, ADDEF_ORIG, 7)) { LOG(log_s("addef site differs")); ok = 0; }
    if (g_base[RVA_PRE_SITE] != 0xE8 || rel32(g_base + RVA_PRE_SITE + 1) != g_base + RVA_PRE) { LOG(log_s("preprocess site differs")); ok = 0; }
    for (i = 0; i < 5; i++) if (g_base[D2RT_SITES[i]] != 0xE8 || rel32(g_base + D2RT_SITES[i] + 1) != g_base + RVA_D2RT) { LOG(log_s("d2rt site differs: "); log_x(D2RT_SITES[i])); ok = 0; }
    if (!ok) { LOG(log_s("unsupported build, nothing hooked")); return 0; }
    g_stubs = alloc_near(g_base + 0x3d1106);
    if (!g_stubs) { LOG(log_s("no memory near WHGame.dll")); return 0; }
    g_pre_orig = (PFN_Pre)(void *)(g_base + RVA_PRE); g_d2rt = (PFN_D2RT)(void *)(g_base + RVA_D2RT);
    if (!patch_call(0x3d1106, 7, (void *)my_addef)) LOG(log_s("addef hook failed"));
    if (!patch_call(RVA_PRE_SITE, 5, (void *)my_pre)) LOG(log_s("preprocess hook failed"));
    for (i = 0; i < 5; i++) if (!patch_call(D2RT_SITES[i], 5, (void *)my_d2rt)) LOG(log_s("d2rt hook failed"));
    if (!same(g_base + RVA_SETCAM, SETCAM_ORIG, 8)) LOG(log_s("setcam entry differs: clip fix off"));
    else if (!hook_entry(RVA_SETCAM, SETCAM_ORIG, 8, (void *)my_setcam, (void **)&g_setcam_tramp)) LOG(log_s("setcam hook failed"));
    if (!same(g_base + RVA_RSR_SITE, RSR_ORIG, 8)) LOG(log_s("reflection call site differs: clip bake off"));
    else {   /* thunk: mov edx,edi / mov rcx,r14 / jmp [rip] my_rsr; the site becomes call thunk + 3 nops */
        BYTE *th = g_stubs + 16 * g_nstub, *site = g_base + RVA_RSR_SITE, buf[8]; DWORD old, tmp; g_nstub += 2;
        th[0] = 0x8b; th[1] = 0xd7; th[2] = 0x49; th[3] = 0x8b; th[4] = 0xce; th[5] = 0xFF; th[6] = 0x25; put32(th + 7, 0); *(void **)(th + 11) = (void *)my_rsr;
        buf[0] = 0xE8; put32(buf + 1, (INT64)(ULONG_PTR)th - (INT64)(ULONG_PTR)(site + 5)); buf[5] = buf[6] = buf[7] = 0x90;
        if (VirtualProtect(site, 8, PAGE_EXECUTE_READWRITE, &old)) { memcpy(site, buf, 8); VirtualProtect(site, 8, old, &tmp); FlushInstructionCache(GetCurrentProcess(), site, 8); }
        else LOG(log_s("reflection call hook failed"));
    }
    LOG(log_s("hooks installed"));
    for (;;) {
        { int k; for (k = 0; k < 5; k++) {   /* PWRDebug.clipmode: first char 0 = no clip, 1 = engine plane, 2 = flipped for reverse depth; absent = 1 */
            WCHAR fp[MAX_PATH + 32], *d = fp, *a = g_dir; const WCHAR *b = L"PWRDebug.clipmode"; HANDLE h; char c = '1', tx[64]; DWORD rd = 0; int m; float v[3];
            Sleep(2000);
            while (*a) *d++ = *a++; while (*b) *d++ = *b++; *d = 0;
            h = CreateFileW(fp, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
            if (h != INVALID_HANDLE_VALUE) { ReadFile(h, tx, 63, &rd, NULL); CloseHandle(h); if (rd) c = tx[0]; }
            tx[rd < 64 ? rd : 63] = 0;
            m = c >= '0' && c <= '2' ? c - '0' : c == 'x' ? 3 : 1;
            if (m == 3) {   /* "x A B C": plane' = A*P + B*w + C*z (reverse depth only) */
                const char *q = tx + 1; int i;
                for (i = 0; i < 3; i++) {
                    float sg = 1, iv = 0, sc = 1; while (*q == ' ' || *q == '\t') q++;
                    if (*q == '-') { sg = -1; q++; } else if (*q == '+') q++;
                    while (*q >= '0' && *q <= '9') iv = iv * 10 + (float)(*q++ - '0');
                    if (*q == '.') { q++; while (*q >= '0' && *q <= '9') { sc *= 0.1f; iv += sc * (float)(*q++ - '0'); } }
                    v[i] = sg * iv;
                }
            }
            if (m != g_clipmode || (m == 3 && (v[0] != g_ca || v[1] != g_cb || v[2] != g_cc))) {
                if (m == 3) { g_ca = v[0]; g_cb = v[1]; g_cc = v[2]; }
                g_clipmode = m; g_rsr_baked = 0; g_rsr_rev = 0; g_diag = 1;
                LOG(log_s("clip mode "); log_i(m); if (m == 3) { log_s(" A "); log_f(g_ca); log_s(" B "); log_f(g_cb); log_s(" C "); log_f(g_cc); });
            }
        } }
        LOG(log_s("count: surface AddEf "); log_u((ULONGLONG)g_addef_n); log_s(", EF_Preprocess calls "); log_u((ULONGLONG)g_pre_n); log_s(" items "); log_u((ULONGLONG)g_pre_items);
            log_s(", D2RT calls "); log_u((ULONGLONG)g_d2rt_n); log_s(" true "); log_u((ULONGLONG)g_d2rt_true); log_s(" slow(>0.3ms) "); log_u((ULONGLONG)g_d2rt_slow);
            log_s(" total us "); log_u((ULONGLONG)g_d2rt_us); log_s(" max us "); log_u((ULONGLONG)g_d2rt_max); log_s(", fixes nocam "); log_u((ULONGLONG)g_fix_nocam); log_s(" update "); log_u((ULONGLONG)g_fix_upd);
            log_s(", mirror passes "); log_u((ULONGLONG)g_cam_wins); log_s(" camera sets "); log_u((ULONGLONG)g_cam_calls); log_s(" re-armed "); log_u((ULONGLONG)g_cam_rearm);
            log_s(", scene reflections "); log_u((ULONGLONG)g_rsr_n); log_s(" clip baked "); log_u((ULONGLONG)g_rsr_baked); log_s(" reverse-depth "); log_u((ULONGLONG)g_rsr_rev));
    }
}
BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        HMODULE pin; HANDLE th; DWORD n;
        DisableThreadLibraryCalls(self);
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)(void *)worker, &pin);
        InitializeCriticalSection(&g_cs);
        n = GetModuleFileNameW(self, g_dir, MAX_PATH);
        while (n && g_dir[n - 1] != L'\\' && g_dir[n - 1] != L'/') n--;
        g_dir[n] = 0;
        { WCHAR *d = g_log_path, *a = g_dir; const WCHAR *b = L"PWRDebug.log"; while (*a) *d++ = *a++; while (*b) *d++ = *b++; *d = 0; }
        LOG(log_s("PWRDebug 0.7 (logs; clipmode x A B C; FORCE copies technique preprocess flags into the water surface item; pool texture fix; mirror clip re-arm count; clip bake before RenderSceneReflection, PWRDebug.clipmode 0/1/2, clip diag)"));
        th = CreateThread(NULL, 0, worker, NULL, 0, NULL); if (th) CloseHandle(th);
    }
    return TRUE;
}
