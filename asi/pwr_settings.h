/* pwr_settings.h - the settings of the mod: the .ini, the console variables and the two engine settings they drive (included by pwr_core.c). */
/* ---- settings: PlanarWaterReflections.ini beside the .asi (optional; start values only: after the
 * start the console variables w_<Key> hold the settings, see cv_frame). Lines "Key=Value", ';' = comment.
 *   ViewDistance=0.3     view distance inside the mirror (e_RecursionViewDistRatio; the game's own value is 0.1). Main cost
 *                        (object count; mesh detail/LOD makes no difference): lake, per mirror draw 4.8 ms at 0.5, 2.3 ms
 *                        at 0.3, 1.4 ms at 0.2, 0.8 ms at 0.1. What the mirror leaves out falls back to the stock reflection.
 *   UpdatesPerSecond=0   0 = every frame (default: no stepping); N = at most N redraws per second, the last one stays between
 *   UpdateEveryFrames=0  N > 0 = redraw exactly every Nth frame (2 = half the frame rate, whatever it is) and ignore
 *                        UpdatesPerSecond; 0 = use UpdatesPerSecond
 *   SkipHidden=1         no mirror while no water is really in view (pwr_visible.h)
 *   Resolution=1.0       mirror texture size as a fraction of the screen size */
static struct { int quality; float viewdist, rate, res; int blend; float bframes, bblur; int every, motion, skip; } S = { 3, 0.3f, 30.0f, 1.0f, 1, 0.0f, 2.0f, 0, 1, 1 };   /* bframes 0 = fade over the whole gap between two mirror draws (2 frames at 60 fps) */
static volatile int g_ticks_pub; static int g_resize_tick = -1;
static volatile LONG g_cvar_due = 1; static LONGLONG g_last_draw_q, g_last_draw_n; static volatile LONG g_rate_skip, g_resizes;
static void ini_poll(void)
{
    WCHAR fp[MAX_PATH + 48]; DWORD err; char *text, *p, *k, *v;
    int q = 3, bl = 1, ev = 0, mo = 1, sk = 1; float vd = 0.3f, rate = 30.0f, res = 1.0f, bf = 0.0f, bb = 2.0f;   /* defaults: same values as S above */
    wcpy(fp, g_dir, L"PlanarWaterReflections.ini");
    p = text = ini_load(fp, &err);
    while (p && ini_next(&p, &k, &v)) {
        if (ini_is(k, "ViewDistance")) vd = ini_num(v, vd);
        else if (ini_is(k, "UpdatesPerSecond")) rate = ini_num(v, rate);
        else if (ini_is(k, "UpdateEveryFrames")) ev = (int)ini_num(v, (float)ev);
        else if (ini_is(k, "Resolution")) res = ini_num(v, res);
        else if (ini_is(k, "Blend")) bl = ini_num(v, (float)bl) != 0;
        else if (ini_is(k, "BlendFrames")) bf = ini_num(v, bf);
        else if (ini_is(k, "BlendBlur")) bb = ini_num(v, bb);
        else if (ini_is(k, "MotionUpdate")) mo = ini_num(v, (float)mo) != 0;
        else if (ini_is(k, "SkipHidden")) sk = ini_num(v, (float)sk) != 0;
    }
    ini_free(text);
    if (q < 1) q = 1; if (q > 4) q = 4;
    if (vd < 0.05f) vd = 0.05f; if (vd > 2.0f) vd = 2.0f;
    if (rate < 0) rate = 0;
    if (ev < 0) ev = 0; if (ev > 12) ev = 12;
    if (res < 0.1f) res = 0.1f; if (res > 1.0f) res = 1.0f;
    if (bf < 0) bf = 0; if (bf > 12) bf = 12; if (bb < 0) bb = 0; if (bb > 3.5f) bb = 3.5f;
    if (q != S.quality || vd != S.viewdist || rate != S.rate || res != S.res || bl != S.blend || bf != S.bframes || bb != S.bblur || ev != S.every || mo != S.motion || sk != S.skip || !g_ini_logged) {
        S.quality = q; S.viewdist = vd; S.rate = rate; S.res = res; S.blend = bl; S.bframes = bf; S.bblur = bb; S.every = ev; S.motion = mo; S.skip = sk; g_ini_logged = 1; g_cvar_due = 1; g_resizes = 0;
        LOG(log_s("settings: Quality "); log_i(q); log_s(" ViewDistance "); log_f(vd); log_s(" UpdatesPerSecond "); log_f(rate); log_s(" UpdateEveryFrames "); log_i(ev); log_s(" Resolution "); log_f(res); log_s(" Blend "); log_i(bl); log_s(" BlendFrames "); log_f(bf); log_s(" BlendBlur "); log_f(bb); log_s(" MotionUpdate "); log_i(mo); log_s(" SkipHidden "); log_i(sk);
            log_s(text ? " (PlanarWaterReflections.ini)" : " (defaults, no .ini)"));
    }
}
/* main thread: the two engine settings the mirror needs (console ExecuteString, silent, at once) */
typedef void (*PFN_Exec2)(void *con, const char *cmd, int silent, int deferred);
static void cvars_apply(void)
{
    void *con = *(void **)(g_base + g_at[A_CONSOLE]); char c1[48] = "e_RecursionViewDistRatio 0.00", c2[32] = "r_ReflectionsQuality 0"; int v = (int)(S.viewdist * 100.0f + 0.5f);
    if (!con) return;
    c1[25] = (char)('0' + v / 100); c1[27] = (char)('0' + v / 10 % 10); c1[28] = (char)('0' + v % 10); c2[21] = (char)('0' + S.quality);
    ((PFN_Exec2)(*(void ***)con)[35])(con, c1, 1, 0); ((PFN_Exec2)(*(void ***)con)[35])(con, c2, 1, 0);
    if (InterlockedExchange(&g_cvar_due, 0) == 1) LOG(log_s("engine settings applied: "); log_s(c1); log_s(", "); log_s(c2));
}
/* ---- console variables w_*: the same settings, changeable in the game console while playing. The .ini (or the defaults)
 * gives the start values; once the variables exist they are the truth and the .ini is not read again until the next start.
 * IConsole: slot 5 RegisterFloat(name, value, flags, help, cb), slot 23 GetCVar(name); ICVar slot 4 GetFVal. The engine keeps
 * the name/help pointers, so the text lives in a parked block. Main thread (my_pre), read once per frame. ---- */
typedef void *(*PFN_RegF)(void *con, const char *name, float v, int flags, const char *help, void *cb);
typedef void *(*PFN_GetCV)(void *con, const char *name);
typedef float (*PFN_FVal)(void *cv);
#define NCV 9
static const struct { const char *name, *help; float lo, hi; } CVD[NCV] = {
    { "w_ViewDistance", "Planar water reflections: view distance inside the mirror, 0.05..2 (main cost)", 0.05f, 2.0f },
    { "w_UpdatesPerSecond", "Planar water reflections: mirror redraws per second, 0 = every frame", 0, 1000.0f },
    { "w_UpdateEveryFrames", "Planar water reflections: redraw every Nth frame (2 = half the frame rate), 0 = use w_UpdatesPerSecond", 0, 12.0f },
    { "w_Resolution", "Planar water reflections: mirror size as a fraction of the screen, 0.1..1", 0.1f, 1.0f },
    { "w_Blend", "Planar water reflections: 1 = fade between two mirror images, 0 = off", 0, 1.0f },
    { "w_BlendFrames", "Planar water reflections: fade length in frames, 0 = the whole gap between two redraws", 0, 12.0f },
    { "w_BlendBlur", "Planar water reflections: blur in pixels at the middle of the fade, 0..3.5", 0, 3.5f },
    { "w_MotionUpdate", "Planar water reflections: 1 = redraw the mirror at once when the view turns or moves a lot, 0 = off", 0, 1.0f },
    { "w_SkipHidden", "Planar water reflections: 1 = no mirror while the water is hidden (faster), 0 = always draw it", 0, 1.0f } };
static void *g_cv[NCV]; static int g_cv_reg;
static float s_get(int i) { switch (i) { case 0: return S.viewdist; case 1: return S.rate; case 2: return (float)S.every; case 3: return S.res; case 4: return (float)S.blend; case 5: return S.bframes; case 6: return S.bblur; case 7: return (float)S.motion; default: return (float)S.skip; } }
static void s_set(int i, float v) { switch (i) { case 0: S.viewdist = v; break; case 1: S.rate = v; break; case 2: S.every = (int)v; break; case 3: S.res = v; break; case 4: S.blend = v != 0; break; case 5: S.bframes = v; break; case 6: S.bblur = v; break; case 7: S.motion = v != 0; break; default: S.skip = v != 0; } }
static void cv_frame(void)
{
    void *con = *(void **)(g_base + g_at[A_CONSOLE]); int i, ch = 0;
    if (!con || !g_ini_logged) return;
    if (!g_cv_reg) {
        char *tx = (char *)H->park("pwr_cvtext9", NCV * 192); int n = 0;
        if (!tx) return;
        for (i = 0; i < NCV; i++) {
            char *nm = tx + i * 192, *hp = nm + 40; const char *a; char *d;
            if (!*nm) { for (a = CVD[i].name, d = nm; *a; ) *d++ = *a++; *d = 0; for (a = CVD[i].help, d = hp; *a; ) *d++ = *a++; *d = 0; }
            g_cv[i] = ((PFN_GetCV)(*(void ***)con)[23])(con, nm);
            if (!g_cv[i]) g_cv[i] = ((PFN_RegF)(*(void ***)con)[5])(con, nm, s_get(i), 0, hp, NULL);
            if (g_cv[i]) n++;
        }
        g_cv_reg = 1; LOG(log_s("console variables w_*: "); log_i(n); log_s(" of "); log_i(NCV); log_s(" ready"));
    }
    for (i = 0; i < NCV; i++) if (g_cv[i]) {
        float v = ((PFN_FVal)(*(void ***)g_cv[i])[4])(g_cv[i]);
        if (!(v >= CVD[i].lo)) v = CVD[i].lo; if (v > CVD[i].hi) v = CVD[i].hi;
        if (i == 2 || i == 4 || i >= 7) v = (float)(int)(v + 0.5f);
        if (v != s_get(i)) { s_set(i, v); ch = 1; LOG(log_s("console: "); log_s(CVD[i].name); log_s(" = "); log_f(s_get(i))); }
    }
    if (ch) { g_cvar_due = 1; g_resizes = 0; }
}

