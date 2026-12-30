/* pwr_select.h - which water gets the mirror of this frame, and the once-per-frame hook (included by pwr_core.c). */
/* ---- H2: EF_Preprocess(this, items, nums, nume, pRenderFunc, x) ---- */
typedef int (*PFN_Pre)(void *self, BYTE *items, unsigned nums, unsigned nume, void *func, void *x);
static PFN_Pre g_pre_orig; static volatile LONG g_pre_n, g_pre_items;
static struct { ULONG_PTR vt; DWORD bf; } g_seen2[32]; static int g_nseen2;
/* ---- one mirror plane per frame ----
 * Every water volume in view asks for the mirror (FX_DrawToRenderTarget) and all share ONE texture, so two volumes at
 * different heights overwrite each other's mirror (measured: lake 25.91 m + a second volume 26.87 m -> the picture flips).
 * Choice: the volume whose world box (SParams +0x2c min, +0x38 max) is nearest to the camera; candidates are collected
 * during one frame's requests and the winner is used for the next frame. EF_Preprocess (my_pre) runs once per frame. */
typedef BYTE *(*PFN_GetCam2)(void *rd);
static float g_cam[3]; static int g_have_cam;
/* camera at the last mirror draw; a large change since then asks for a new mirror at once (MotionUpdate) */
static float g_fwd[3], g_dcam[3], g_dfwd[3], g_ifwd[2][3], g_icam[2][3]; static volatile float g_mo_cos = -2.0f, g_mo_dist = 0, g_stale_min = 1.0f, g_stale_dmax; static volatile LONG g_mo_forced, g_mo_noblend;
static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float dist2(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return x * x + y * y + z * z; }
static volatile float g_sel_h;
static int g_mo_set = -1;
/* A step shifts the reflections by step / distance, and nothing in the mirror is nearer than the water: from a hill above it a longer step is as
 * invisible as 0.1 m is at eye height beside it (1.7 m) */
static float mo_dist(void) { float s = 0.06f * (g_cam[2] - g_sel_h); return s > g_mo_dist ? s : g_mo_dist; }
static int cam_moved(void) { if (g_mo_set != S.motion) { g_mo_set = S.motion; if (S.motion) { g_mo_cos = 0.99985f; g_mo_dist = 0.1f; } else { g_mo_cos = -2.0f; g_mo_dist = 0; } }
    return g_have_cam && (dot3(g_fwd, g_dfwd) < g_mo_cos || (g_mo_dist > 0 && dist2(g_cam, g_dcam) > mo_dist() * mo_dist())); }
static struct { float h, dist; int n; float lo[2], hi[2]; } g_cand[8]; static int g_ncand; static struct { float h, dist; int n; } g_snap[8]; static int g_snap_n;
static volatile int g_sel_on = 1, g_sel_valid; static volatile LONG g_sel_skip, g_sel_draw, g_sel_changes;
static float f_abs(float v) { return v < 0 ? -v : v; }
static float sqrt_f(float v) { float r = v > 1 ? v : 1; int i; if (v <= 0) return 0; for (i = 0; i < 24; i++) r = 0.5f * (r + v / r); return r; }

static volatile float g_sel_new; static volatile LONG g_sel_log;
static volatile float g_pick_h; static volatile float g_hy_m = 1.5f; static volatile int g_hy_hold = 4; static int g_hy_miss; static volatile LONG g_sel_force;
/* the surfaces asked for in this frame, for the count on the render thread */
static void vis_publish(void)
{
    int i, k = g_vis_cur ^ 1; VisIn *v = &g_vis_in[k];
    memcpy(v->cam, g_cam, 12); v->n = g_have_cam ? g_ncand : 0; v->frame = g_pre_n;
    for (i = 0; i < g_ncand; i++) { v->b[i].h = g_cand[i].h; memcpy(v->b[i].lo, g_cand[i].lo, 8); memcpy(v->b[i].hi, g_cand[i].hi, 8); }
    InterlockedExchange(&g_vis_cur, k);
}
static void sel_frame(void *rd)
{
    int i, b = -1, any = 0, seen[8]; BYTE *cam; float old[3], oldf[3];
    for (i = 0; i < g_ncand; i++) { seen[i] = vis_seen(g_cand[i].h); if (seen[i] > any) any = seen[i]; }   /* any = rays on the water seen best */
    if (g_ncand) { int hid = !any; if (g_hidden && !hid) g_sel_force = g_vis_back = 1; g_hidden = hid; }   /* nothing of it in view: no mirror until some is */
    vis_publish();
    /* the nearest water, but not a pond behind a bush while a river fills the picture: at least a quarter of the best count, an eighth to stay */
    for (i = 0; i < g_ncand; i++) if (seen[i] * 4 >= any && (b < 0 || g_cand[i].dist < g_cand[b].dist - 0.01f)) b = i;
    /* keep the level in use: another one must be nearer by g_hy_m metres, and a level that is not asked for (water
     * out of view for a moment) is kept for g_hy_hold frames. Without this the choice flips where two waters meet. */
    if (g_pick_h > 0) for (i = 0; i < g_ncand; i++) if (f_abs(g_cand[i].h - g_pick_h) <= 0.05f) { b = i; goto picked; }   /* dev: "!pk H" */
    if (b >= 0 && g_sel_valid) {
        int c = -1; for (i = 0; i < g_ncand; i++) if (f_abs(g_cand[i].h - g_sel_h) <= 0.02f) c = i;
        if (c >= 0) { g_hy_miss = 0; if (c != b && seen[c] * 8 >= any && (b < 0 || sqrt_f(g_cand[c].dist) < sqrt_f(g_cand[b].dist) + g_hy_m)) b = c; }
        else if (++g_hy_miss <= g_hy_hold) b = -1;
    }
picked:
    if (b >= 0) { if (!g_sel_valid || f_abs(g_cand[b].h - g_sel_h) > 0.02f) { InterlockedIncrement(&g_sel_changes); g_sel_new = g_cand[b].h; g_sel_force = 1; if (!g_sel_log) { g_snap_n = g_ncand; for (i = 0; i < g_ncand; i++) { g_snap[i].h = g_cand[i].h; g_snap[i].dist = g_cand[i].dist; g_snap[i].n = g_cand[i].n; } g_sel_log = 1; } } g_sel_h = g_cand[b].h; g_sel_valid = 1; }
    g_ncand = 0;
    cam = ((PFN_GetCam2)(*(void ***)rd)[0x198 / 8])(rd);
    memcpy(old, g_cam, 12); memcpy(oldf, g_fwd, 12);
    if (cam) { g_cam[0] = *(float *)(cam + 0x0c); g_cam[1] = *(float *)(cam + 0x1c); g_cam[2] = *(float *)(cam + 0x2c);
        g_fwd[0] = *(float *)(cam + 0x04); g_fwd[1] = *(float *)(cam + 0x14); g_fwd[2] = *(float *)(cam + 0x24); g_have_cam = 1;
        if (dist2(old, g_cam) > 9 || dot3(oldf, g_fwd) < 0.8f) g_vis_from = g_pre_n + 2;   /* a cut: the picture of this frame is the first of the new place */
        if (g_sel_draw > 0) { float c = dot3(g_fwd, g_ifwd[0]), d = dist2(g_cam, g_icam[0]); if (c < g_stale_min) g_stale_min = c; if (d > g_stale_dmax) g_stale_dmax = d; } }
}
/* 1 = this element may draw the mirror this frame */
static int sel_ask(void *re, float h)
{
    BYTE *p = *(BYTE **)((BYTE *)re + 0x38); float d = 0, v; int i, k;
    if (p && g_have_cam) {
        for (k = 0; k < 3; k++) { float lo = *(float *)(p + 0x2c + 4 * k), hi = *(float *)(p + 0x38 + 4 * k); v = g_cam[k] < lo ? lo - g_cam[k] : g_cam[k] > hi ? g_cam[k] - hi : 0; if (k == 2) v *= 0.25f; d += v * v; }
        for (i = 0; i < g_ncand; i++) if (f_abs(g_cand[i].h - h) <= 0.02f) break;
        if (i == g_ncand && g_ncand == 8) { int f = 0; for (k = 1; k < 8; k++) if (g_cand[k].dist > g_cand[f].dist) f = k; if (d < g_cand[f].dist) { g_cand[f] = g_cand[7]; i = g_ncand = 7; } }   /* full: the farthest one goes */
        if (i == g_ncand && g_ncand < 8) { g_cand[i].h = h; g_cand[i].dist = d; g_cand[i].n = 0; for (k = 0; k < 2; k++) { g_cand[i].lo[k] = 1e9f; g_cand[i].hi[k] = -1e9f; } g_ncand++; }
        if (i < g_ncand) { if (d < g_cand[i].dist) g_cand[i].dist = d; g_cand[i].n++;
            for (k = 0; k < 2; k++) { float lo = *(float *)(p + 0x2c + 4 * k), hi = *(float *)(p + 0x38 + 4 * k); if (lo < g_cand[i].lo[k]) g_cand[i].lo[k] = lo; if (hi > g_cand[i].hi[k]) g_cand[i].hi[k] = hi; } }
    }
    if (!g_sel_on || !g_sel_valid) return 1;
    return f_abs(h - g_sel_h) <= 0.02f;
}
/* ---- dev: per-frame record of the mirror requests; anything odd is logged as "anomaly:" (budget reset by "!an") ---- */
static struct { int asks, draw, fail, selskip, rateskip, bq; LONGLONG us; } g_fr; static DWORD g_usr[32], g_usf[32], g_occr[32]; static volatile LONG g_usr_i; static volatile LONG g_occ_calls;
static int g_noask_run, g_had_ask, g_allskip; static float g_us_avg;
#ifdef PWR_STATIC
#define ANOM(...) do { } while (0)
#else
static int g_an_left = 300;
#define ANOM(...) do { if (g_an_left > 0) { g_an_left--; LOG(log_s("anomaly: frame "); log_u((ULONGLONG)g_pre_n); log_s(" camz-plane "); log_f(g_cam[2] - g_sel_h); log_s(": "); __VA_ARGS__); } } while (0)
#endif
static void frame_check(void)
{
    if (g_fr.asks == 0) { if (g_had_ask) g_noask_run++; }
    else { if (g_noask_run > 0 && g_noask_run <= 240) ANOM(log_s("no mirror request for "); log_i(g_noask_run); log_s(" frames")); g_noask_run = 0; g_had_ask = 1; }
    if (g_fr.fail) ANOM(log_s("mirror draw failed"));
    if (g_fr.asks && !g_fr.bq) ANOM(log_s("requests "); log_i(g_fr.asks); log_s(" but no blend command, sel skips "); log_i(g_fr.selskip); log_s(" rate skips "); log_i(g_fr.rateskip));
    if (g_fr.asks) { int a = g_fr.selskip == g_fr.asks; if (a != g_allskip) { g_allskip = a; ANOM(log_s(a ? "every request refused by the plane choice" : "plane choice accepts again")); } }
    if (g_fr.draw && !g_fr.fail) { float u = (float)g_fr.us;
        if (g_us_avg > 0 && (u < 0.45f * g_us_avg || u > 3.0f * g_us_avg)) ANOM(log_s("mirror cost "); log_u((ULONGLONG)g_fr.us); log_s(" us, average "); log_f(g_us_avg));
        g_us_avg = g_us_avg > 0 ? g_us_avg * 0.9f + u * 0.1f : u; }
}
#ifdef PWR_MEASURE   /* build.sh measure: one log line per second for rides (frames, frames with a water request, mirror draws, early ones, main-thread time) */
static LONGLONG g_qpf; static LONGLONG g_ms_t, g_ms_us; static LONG g_ms_f, g_ms_a, g_ms_d0, g_ms_m0; static volatile LONG g_mo_forced2;
static void measure(void)
{
    LARGE_INTEGER q; QueryPerformanceCounter(&q); g_ms_f++; if (g_fr.asks) g_ms_a++;
    if (!g_ms_t) g_ms_t = q.QuadPart;
    if (q.QuadPart - g_ms_t < g_qpf) return;
    LOG(log_s("M frames "); log_i(g_ms_f); log_s(" asked "); log_i(g_ms_a); log_s(" draws "); log_i(g_sel_draw - g_ms_d0); log_s(" early "); log_i(g_mo_forced2 - g_ms_m0); log_s(" us "); log_u((ULONGLONG)(g_ms_us * 1000000 / g_qpf)); log_s(" water "); log_f(g_sel_h); log_s(" hidden "); log_i(g_vis_skip); { int i; for (i = 0; i < 16; i++) if (g_vis_t[i].checked && vis_ms() - g_vis_t[i].checked < 1000) { log_s(" ["); log_f(g_vis_t[i].h); log_s(" "); log_i(g_vis_t[i].count); log_s("]"); } } log_s(" cam "); log_f(g_cam[0]); log_s(" "); log_f(g_cam[1]); log_s(" "); log_f(g_cam[2]));
    g_ms_t = q.QuadPart; g_ms_f = g_ms_a = 0; g_ms_us = 0; g_ms_d0 = g_sel_draw; g_ms_m0 = g_mo_forced2;
}
#endif
static void crc_fix(void);
static int my_pre(void *self, BYTE *items, unsigned nums, unsigned nume, void *func, void *x)
{
    unsigned i; int j, n, r;
    InterlockedIncrement(&g_pre_n); InterlockedExchangeAdd(&g_pre_items, (LONG)(nume - nums));
#ifdef PWR_MEASURE
    measure();
#endif
    crc_fix(); sel_frame(self); cv_frame();
#ifndef PWR_STATIC   /* dev log */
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
#endif
    memset(&g_fr, 0, sizeof g_fr);
    r = g_pre_orig(self, items, nums, nume, func, x);
    frame_check();
    return r;
}

