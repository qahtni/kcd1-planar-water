/* pwr_surface.h - the water surface asks for its mirror when it is handed to the renderer (included by pwr_core.c). */
#ifndef PWR_STATIC   /* dev log */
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
#endif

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
#ifndef PWR_STATIC   /* dev log */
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
#endif
    if (FORCE && (tf & 0xfff00000u) && (pf & ((tf & 0xfff00000u) | 0x40)) != ((tf & 0xfff00000u) | 0x40)) *(DWORD *)(sh + 0x14) = pf | (tf & 0xfff00000u) | 0x40;
}

/* ---- H1: water surface EF_AddEf (virtual CD3D9Renderer slot 0x4c0) ---- */
typedef void (*PFN_AddEf)(void *self, void *re, BYTE *sh, void *obj, void *pass, int nList, int nAW, void *sorter);
static volatile LONG g_addef_n;
static struct { ULONG_PTR vt; void *shader; int tech; DWORD pf; } g_seen1[32]; static int g_nseen1;
static void *volatile g_water_sh;   /* the shader of the last water volume item seen */
static void my_addef(void *self, void *re, BYTE *sh, void *obj, void *pass, int nList, int nAW, void *sorter)
{
    PFN_AddEf orig = (PFN_AddEf)(*(void ***)self)[0x4c0 / 8];
    void *shader = *(void **)sh; int tech = *(int *)(sh + 0x10); DWORD pf = *(DWORD *)(sh + 0x14); ULONG_PTR vt = vt_rva(re); int i, n;
    InterlockedIncrement(&g_addef_n);
    if (vt == g_at[A_WVRE] && shader) g_water_sh = shader;
    tech_check(shader, sh, tech);
#ifndef PWR_STATIC   /* dev log */
    EnterCriticalSection(&g_cs);
    for (i = 0, n = g_nseen1; i < n; i++) if (g_seen1[i].vt == vt && g_seen1[i].shader == shader && g_seen1[i].tech == tech && g_seen1[i].pf == pf) break;
    if (i == n && n < 32) {
        g_seen1[n].vt = vt; g_seen1[n].shader = shader; g_seen1[n].tech = tech; g_seen1[n].pf = pf; g_nseen1 = n + 1;
        log_s("surface AddEf: re vt "); log_x(vt); log_s(" shader "); log_x((ULONG_PTR)shader); log_s(" shader vt "); log_x(vt_rva(shader));
        log_s(" tech "); log_i(tech); log_s(" preprocFlags "); log_x(pf); log_s(" nList "); log_i(nList); log_s(" nAW "); log_i(nAW);
        log_s(" obj "); log_x((ULONG_PTR)obj); if (shader) log_names(shader); log_end();
    }
    LeaveCriticalSection(&g_cs);
#endif
    orig(self, re, sh, obj, pass, nList, nAW, sorter);
}

