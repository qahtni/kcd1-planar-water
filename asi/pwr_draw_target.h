/* pwr_draw_target.h - the mirror's texture: created before its first use, kept at the wanted size (included by pwr_core.c). */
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
static volatile LONG g_size_req, g_size_w, g_size_h, g_size_log, g_size_manual;   /* test cmd "!s W H": resize the mirror texture; "!s" = log its size */
static int env_prepare(void *self, BYTE *rt)
{
    DWORD fl; int pool, cnt; BYTE *arr, *dt;
    if (!rt) return 0;
    fl = *(DWORD *)(rt + 0x60); pool = *(int *)(rt + 0x2c);
    if (pool < 0 || !(fl & 0x80)) return 0;
    arr = *(BYTE **)(g_base + g_at[A_RT2D]); cnt = *(int *)(g_base + g_at[A_RT2DN]);
    if (!arr || pool >= cnt) return 0;
    dt = *(BYTE **)(arr + 0x108 * (SIZE_T)pool + 0x18);
    if (dt && (g_size_req || g_size_log)) {
        void *tx; void **rvt = *(void ***)self;
        if (InterlockedExchange(&g_size_req, 0)) ((PFN_DynUpd)(*(void ***)dt)[0x60 / 8])(dt, (int)g_size_w, (int)g_size_h);
        InterlockedExchange(&g_size_log, 0); tx = *(void **)(dt + 0x98);
        LOG(log_s("mirror texture: dyn "); log_x((ULONG_PTR)dt); log_s(" tex "); log_x((ULONG_PTR)tx);
            if (tx) { log_s(" size "); log_i(((PFN_Dim)(*(void ***)tx)[0x28 / 8])(tx)); log_s("x"); log_i(((PFN_Dim)(*(void ***)tx)[0x30 / 8])(tx)); }
            log_s(" renderer size "); log_i(((PFN_Dim)rvt[0x230 / 8])(self)); log_s("x"); log_i(((PFN_Dim)rvt[0x228 / 8])(self));
            log_s(" rt w/h fields "); log_i(*(int *)(rt + 0x20)); log_s("x"); log_i(*(int *)(rt + 0x24)); log_s(" quality cvar "); log_i(0));
    }
    if (dt && *(void **)(dt + 0x98) && g_resize_tick != g_ticks_pub) {   /* keep the mirror texture at screen size x Resolution (at most one resize per 200 ms tick, for the whole session: resolution and upscaler changes) */
        void *tx = *(void **)(dt + 0x98); void **rvt = *(void ***)self;
        int W = (int)((float)((PFN_Dim)rvt[0x230 / 8])(self) * S.res), Hh = (int)((float)((PFN_Dim)rvt[0x228 / 8])(self) * S.res);
        int tw = ((PFN_Dim)(*(void ***)tx)[0x28 / 8])(tx), th = ((PFN_Dim)(*(void ***)tx)[0x30 / 8])(tx);
        if (W >= 64 && Hh >= 64 && (tw != W || th != Hh) && !g_size_manual) {
            ((PFN_DynUpd)(*(void ***)dt)[0x60 / 8])(dt, W, Hh); g_resize_tick = g_ticks_pub; g_sel_force = 1;   /* the new texture is empty: draw now */
            if (InterlockedIncrement(&g_resizes) <= 8) LOG(log_s("mirror texture "); log_i(tw); log_s("x"); log_i(th); log_s(" -> "); log_i(W); log_s("x"); log_i(Hh));
        }
    }
    if (!dt) {
        *(DWORD *)(rt + 0x60) = fl & ~0x80u;
        if (InterlockedIncrement(&g_fix_nocam) <= 3) LOG(log_s("fix: pool slot "); log_i(pool); log_s(" has no texture object yet: this call without the mirror camera"));
        return 1;
    }
    if (!*(void **)(dt + 0x98)) {
        void **rvt = *(void ***)self; int W = ((PFN_Dim)rvt[0x230 / 8])(self), H = ((PFN_Dim)rvt[0x228 / 8])(self);
        float sc = 0.25f; int w = (int)((float)W * sc), h = (int)((float)H * sc);
        ((PFN_DynUpd)(*(void ***)dt)[0x60 / 8])(dt, w, h);
        if (InterlockedIncrement(&g_fix_upd) <= 3) LOG(log_s("fix: pool slot "); log_i(pool); log_s(" texture created by Update("); log_i(w); log_s(","); log_i(h); log_s(") -> "); log_x((ULONG_PTR)*(void **)(dt + 0x98)));
        if (!*(void **)(dt + 0x98)) { *(DWORD *)(rt + 0x60) = fl & ~0x80u; return 1; }
    }
    return 0;
}
