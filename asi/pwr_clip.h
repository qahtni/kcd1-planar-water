/* pwr_clip.h - the mirrored scene is cut off at the water plane (included by pwr_core.c). */
/* ---- H4: CRenderThread::RC_SetCamera (0x2dfda4). It bakes the oblique water-plane clip into the camera command only when
 * RBPF_OBLIQUE_FRUSTUM_CLIPPING (1<<30) is set, then clears the flag (btr at 0xbd6603). FX_DrawToRenderTarget sets the flag
 * once before RenderSceneReflection; any later camera set in the same reflection pass goes out unclipped, so geometry under
 * the water (submerged brushes) lands in the mirror. Fix: while a mirror render runs on this thread and the clip plane is
 * active (TI+0x4f10) with RBPF_MIRRORCAMERA and not RBPF_SHADOWGEN, set the flag again before each camera set.
 * Renderer = *(0x3786ba0), TI = renderer + 0x338 * this->m_nCurThreadFill (+0x44), m_PersFlags at TI+0x4bf0.
 * The file PWRDebug.noclipfix next to the .asi turns the re-arm off (checked every 10 s). */
#define RVA_SETCAM g_at[A_SETCAM]
static const BYTE SETCAM_ORIG[8] = { 0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x08, 0x57 };
typedef void (*PFN_SetCam)(BYTE *rt);
static PFN_SetCam g_setcam_tramp; static volatile int g_clipmode = 4, g_diag = 1; static volatile float g_wh, g_ca = -0.3f, g_cb = 1, g_cc = 0.12f;
static DWORD g_mirror_tid; static int g_win_calls, g_win_rearm, g_win_clip;
static volatile LONG g_cam_wins, g_cam_calls, g_cam_rearm;
static struct { int calls, rearm, clip; } g_seen4[24]; static int g_nseen4;
static void my_setcam(BYTE *rt)
{
#ifndef PWR_STATIC
    if (g_sl_req) { int req = (int)InterlockedExchange(&g_sl_req, 0); if (req) sl_run(req); }
#endif
    if (g_mirror_tid && GetCurrentThreadId() == g_mirror_tid) {
        BYTE *rd = *(BYTE **)(g_base + g_at[A_RENDERER]); int ti = *(int *)(rt + 0x44);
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
/* ---- H5: the RenderSceneReflection call in FX_DrawToRenderTarget (0x201eced: mov edx,edi / mov rcx,r14 / call [rbx+0x18]).
 * Measured with H4: no camera is set between the oblique flag going up (0x201e767) and this call, so the water-plane clip
 * is never baked and submerged geometry draws into the mirror. Fix: send the (mirror) camera once more right here with the
 * flag on: RC_SetCamera bakes the oblique projection (z' = plane . clip pos) and clears the flag; flag restored after.
 * With reverse depth (RBPF_REVERSE_DEPTH 1<<27 in the TI flags) the stock z' would invert the depth order, so the plane is
 * passed as (-n, 1-d): z' = w - plane . pos keeps the clip at the water plane and near-wins under the GREATER test. */
#define RVA_RSR_SITE g_at[A_RSRCALL]
static const BYTE RSR_ORIG[8] = { 0x8b, 0xd7, 0x49, 0x8b, 0xce, 0xff, 0x53, 0x18 };
typedef void (*PFN_RSR)(void *eng, int fl, void *pi, const char *nm);
static volatile LONG g_rsr_n, g_rsr_baked, g_rsr_rev;
typedef void (*PFN_GetM)(void *rd, float *m);
typedef BYTE *(*PFN_GetCam)(void *rd);
/* one-shot check of the clip plane P (TI+0x4f00) against the current (mirror) matrices: test points 20 m ahead of the camera
 * on the water (h), 1 m above and 1 m below; prints P.v and w for row-vector (v*V*Pr) and column-vector (Pr*V*v) maths */
static void clip_diag(BYTE *rd, const float *P, DWORD pf)
{
    float V[16], Pr[16], h = g_wh; void **vt = *(void ***)rd; BYTE *cam = ((PFN_GetCam)vt[0x198 / 8])(rd); int k, i, j;
    float cx = *(float *)(cam + 0x0c), cy = *(float *)(cam + 0x1c), cz = *(float *)(cam + 0x2c), fx = *(float *)(cam + 0x04), fy = *(float *)(cam + 0x14);
    ((PFN_GetM)vt[0x2c8 / 8])(rd, V); ((PFN_GetM)vt[0x2d0 / 8])(rd, Pr);
    LOG(log_s("diag mode "); log_i(g_clipmode); log_s(" flags "); log_x(pf); log_s(" water h "); log_f(h); log_s(" cam "); log_f(cx); log_s(","); log_f(cy); log_s(","); log_f(cz);
        log_s(" fwd "); log_f(fx); log_s(","); log_f(fy); log_s(" P "); log_f(P[0]); log_s(","); log_f(P[1]); log_s(","); log_f(P[2]); log_s(","); log_f(P[3]));
    LOG(log_s("diag V "); for (i = 0; i < 16; i++) { log_f(V[i]); log_s(" "); } log_s("| Pr "); for (i = 0; i < 16; i++) { log_f(Pr[i]); log_s(" "); });
    {   /* test points: distance ahead of the camera (m), height above the water (m); row-vector maths (v*V*Pr) */
        static const float TP[6][2] = { { 20, 0 }, { 20, 1 }, { 20, -1 }, { 5, 0.5f }, { 100, 0 }, { 100, 10 } };
        for (k = 0; k < 6; k++) {
            float v[4], a[4], b[4], d;
            v[0] = cx + TP[k][0] * fx; v[1] = cy + TP[k][0] * fy; v[2] = h + TP[k][1]; v[3] = 1;
            for (j = 0; j < 4; j++) { a[j] = 0; for (i = 0; i < 4; i++) a[j] += v[i] * V[i * 4 + j]; }
            for (j = 0; j < 4; j++) { b[j] = 0; for (i = 0; i < 4; i++) b[j] += a[i] * Pr[i * 4 + j]; }
            d = P[0] * b[0] + P[1] * b[1] + P[2] * b[2] + P[3] * b[3];
            LOG(log_s("diag pt ahead "); log_f(TP[k][0]); log_s(" m, height "); log_f(TP[k][1]); log_s(": clip "); log_f(b[0]); log_s(","); log_f(b[1]); log_s(","); log_f(b[2]); log_s(","); log_f(b[3]);
                log_s(" P.v "); log_f(d); log_s(" | z/w plain "); log_f(b[2] / b[3]); log_s(" w-0.3h "); log_f((b[3] - 0.3f * d) / b[3]));
        }
    }
}
/* per water element: how often it asks for the mirror, how often the scene is really drawn for it, its plane */
typedef int (*PFN_GetPlane)(void *re, float *pl);
static volatile float g_only_h; static volatile LONG g_skip_h, g_every = 1, g_every_skip; static int g_fl_logged, g_draw_mark; static float g_draw_h; static volatile int g_dump_m;
static struct { void *re, *obj; LONG d2rt, rsr; float pl[4], P[4], objz; } g_el[12]; static int g_nel; static void *g_cur_re, *g_cur_obj;
static int el_find(void *re, void *obj)
{
    int i;
    for (i = 0; i < g_nel; i++) if (g_el[i].re == re) return i;
    if (g_nel >= 12) return -1;
    g_el[g_nel].re = re; g_el[g_nel].obj = obj; return g_nel++;
}
/* dev: "!pi" dumps the pass-info block of the next mirror scene call; "!pf OFF HEXMASK" clears those bits of the u32 at
 * pi+OFF for the duration of every mirror scene call (which object classes the mirror draws). */
static volatile LONG g_pi_dump; static volatile int g_pf_off = -1; static volatile DWORD g_pf_mask;
static void rsr_call(void *eng, int fl, void *pi, const char *nm)
{
    DWORD *f = NULL, sv = 0;
    if (pi && InterlockedExchange(&g_pi_dump, 0) && readable(pi, 0x80)) { int k;
        for (k = 0; k < 0x80; k += 0x20) LOG(log_s("pass info +"); log_x((ULONG_PTR)k); log_s(": "); { int j; for (j = 0; j < 0x20; j += 4) { log_x(*(DWORD *)((BYTE *)pi + k + j)); log_s(" "); } }); }
    if (pi && g_pf_off >= 0 && g_pf_mask) { f = (DWORD *)((BYTE *)pi + g_pf_off); sv = *f; *f = sv & ~g_pf_mask; }
    ((PFN_RSR)(*(void ***)eng)[3])(eng, fl, pi, nm);
    if (f) *f = sv;
}
/* dev: "!ts" stores the fill-thread info block (TI, 0x338 bytes at rd+0x4bc0+ti*0x338 .. see my_rsr) of the next mirror scene
 * call, "!td" logs the dwords that differ from the stored one (which per-view state differs between two mirror states). */
static volatile LONG g_ts_req; static BYTE g_ts_buf[0x400]; static int g_ts_ti = -1;
static void ts_do(BYTE *t, int ti)
{
    LONG r = InterlockedExchange(&g_ts_req, 0); BYTE *b = t + 0x4b80; int k, n = 0;
    if (!r || !readable(b, sizeof g_ts_buf)) return;
    if (r == 3) { LOG(log_s("fogc slot "); log_i(ti); log_s(" frame "); log_i(*(int *)(t + 0x4ec0)); for (k = 0x4ed0; k < 0x4ef0; k += 4) { log_s(" "); log_f(*(float *)(t + k)); }); return; }
    if (r == 1) { memcpy(g_ts_buf, b, sizeof g_ts_buf); g_ts_ti = ti; LOG(log_s("ti snapshot stored, slot "); log_i(ti)); return; }
    LOG(log_s("ti diff, slot "); log_i(ti); log_s(" stored slot "); log_i(g_ts_ti));
    for (k = 0; k < (int)sizeof g_ts_buf && n < 60; k += 4) if (*(DWORD *)(b + k) != *(DWORD *)(g_ts_buf + k)) { n++;
        LOG(log_s("ti +"); log_x((ULONG_PTR)(0x4b80 + k)); log_s(": "); log_x(*(DWORD *)(g_ts_buf + k)); log_s(" -> "); log_x(*(DWORD *)(b + k))); }
    LOG(log_s("ti diff end, "); log_i(n); log_s(" dwords"));
}
static void my_rsr(void *eng, int fl, void *pi, const char *nm)
{
    BYTE *rd = *(BYTE **)(g_base + g_at[A_RENDERER]), *rt = rd ? *(BYTE **)(rd + 0xf40) : NULL;
    InterlockedIncrement(&g_rsr_n);
#ifndef PWR_STATIC   /* dev log */
    if (g_fl_logged != fl) { g_fl_logged = fl; LOG(log_s("scene reflection flags "); log_x((ULONG_PTR)(unsigned)fl)); }
#endif
    if (rt && g_setcam_tramp) {
        int ti = *(int *)(rt + 0x44);
        if (ti >= 0 && ti < 2) {
            BYTE *t = rd + (SIZE_T)ti * 0x338; DWORD *pf = (DWORD *)(t + 0x4bf0); float *pl = (float *)(t + 0x4f00), save[4];
            ts_do(t, ti);
            { int e = el_find(g_cur_re, g_cur_obj); if (e >= 0) { g_el[e].rsr++; memcpy(g_el[e].P, pl, 16); } }
#ifndef PWR_STATIC   /* dev log */
            if (g_diag && t[0x4f10]) { g_diag = 0; clip_diag(rd, pl, *pf); }
#endif
            if (g_clipmode == 4 && t[0x4f10] && (*pf & 0x40000000)) {
                /* "y A B C" (clip-re.md fix A): no extra camera set. The render thread applies TI+0x4f00 itself, once per
                 * render list (RT_SetCameraInfo 0x2e05b8, from the TI copy queued by RC_RenderScene inside RenderWorld), so
                 * only the plane is swapped for the duration of the scene call: z' = A*(P.c) + B*w + C*z. */
                float A = g_ca, B = g_cb, C = g_cc;
                memcpy(save, pl, 16);
                pl[0] = A * pl[0]; pl[1] = A * pl[1]; pl[2] = A * pl[2] + C; pl[3] = A * pl[3] + B;
                InterlockedIncrement(&g_rsr_rev);
                rsr_call(eng, fl, pi, nm);
                memcpy(pl, save, 16);
                if (InterlockedIncrement(&g_rsr_baked) == 1) LOG(log_s("clip plane swapped for the scene call (mode y), flags after "); log_x(*pf));
                return;
            }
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
    rsr_call(eng, fl, pi, nm);
}

