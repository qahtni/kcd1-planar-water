/* pwr_dev_measure.h - dev build only: who binds the mirror images, which shader variants the mirror uses (included by pwr_blend.h). */
/* dev measurement: FX_PushRenderTarget(rd, slot, CTexture*, SDepthTexture*, ...) (0x2dce60, Steam): who binds the mirror images, with which depth buffer */
typedef char (*PFN_Push)(void *rd, int slot, BYTE *tex, BYTE *ds, ULONGLONG a, ULONGLONG b, ULONGLONG c, ULONGLONG d);
static PFN_Push g_push_tramp; static const BYTE PUSH_ORIG[7] = { 0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x08 };
static volatile LONG g_push_n, g_push_bad; static struct { int w, h, zw, zh; ULONG_PTR ra, vt; } g_seenp[64]; static int g_nseenp;
static char my_push(void *rd, int slot, BYTE *tex, BYTE *ds, ULONGLONG a1, ULONGLONG b1, ULONGLONG c1, ULONGLONG d1)
{
    BYTE *a = pool_entry(0), *b = pool_entry(POOL_B), *da = a ? *(BYTE **)(a + 0x18) : NULL, *db = b ? *(BYTE **)(b + 0x18) : NULL, *dt = NULL;
    if (g_ready && tex) { if (da && *(BYTE **)(da + 0x98) == tex) dt = da; else if (db && *(BYTE **)(db + 0x98) == tex) dt = db; }
    if (dt) {
        int i, w = ((int (*)(void *))(*(void ***)tex)[0x28 / 8])(tex), h = ((int (*)(void *))(*(void ***)tex)[0x30 / 8])(tex), zw = ds ? *(int *)ds : -1, zh = ds ? *(int *)(ds + 4) : -1;
        ULONG_PTR ra = rva_of(__builtin_return_address(0)), vt = vt_rva(dt);
        InterlockedIncrement(&g_push_n); if (ds && (w > zw || h > zh)) InterlockedIncrement(&g_push_bad);
        for (i = 0; i < g_nseenp; i++) if (g_seenp[i].w == w && g_seenp[i].h == h && g_seenp[i].zw == zw && g_seenp[i].zh == zh && g_seenp[i].ra == ra) break;
        if (i == g_nseenp && i < 64) {
            g_seenp[i].w = w; g_seenp[i].h = h; g_seenp[i].zw = zw; g_seenp[i].zh = zh; g_seenp[i].ra = ra; g_nseenp = i + 1;
            LOG(log_s(ds && (w > zw || h > zh) ? "PUSH TOO LARGE: mirror " : "push: mirror "); log_i(w); log_s("x"); log_i(h); log_s(" depth "); log_x(rva_of(ds)); log_s(" "); log_i(zw); log_s("x"); log_i(zh);
                log_s(" slot "); log_i(slot); log_s(" caller "); log_x(ra); log_s(" dyn vt "); log_x(vt); (void)0);
        }
    }
    return g_push_tramp(rd, slot, tex, ds, a1, b1, c1, d1);
}
/* dev measurement: the state the shader variant is chosen from (0x2ea2b8, one call per batch) for the first 200 batches after the mirror's matrix */
static DWORD g_mirror_rt;
#define MIRROR_WIN do { g_mirror_rt = GetCurrentThreadId(); g_bw = 1500; } while (0)
typedef void (*PFN_Batch)(void *a, void *b, void *c, void *d); static PFN_Batch g_batch_tramp; static volatile LONG g_bw; static LONG g_bs[8], g_mfog, g_mnofog; static struct { ULONGLONG m; int n; } g_ms[16]; static int g_nm;
static void my_batch(void *a, void *b, void *c, void *d)
{
    if (g_bw > 0) {
        BYTE *rd = *(BYTE **)(g_base + g_at[A_RENDERER]);
        if (rd && GetCurrentThreadId() == g_mirror_rt) {
            DWORD f = *(DWORD *)(rd + 0x5a24), ti = *(DWORD *)(rd + 0x4bec), of = *(DWORD *)(rd + 0x4a04); int en = ti < 2 ? rd[0x4ed0 + ti * 0x338] : 99;
            if (f & 0x100000) { g_bw = 0; goto out; }   /* the main view begins */
            g_bw--; g_bs[0]++; if (f & 1) g_bs[1]++; if (f & 0x100000) g_bs[2]++; if (en) g_bs[3]++; if (of & 0x200) g_bs[4]++; if (ti == 1) g_bs[5]++; g_bs[6] |= (LONG)f; g_bs[7] = *(LONG *)(rd + 0x4bf0 + (ti & 1) * 0x338);
        }
    }
out:
    if (g_bw > 0 && GetCurrentThreadId() == g_mirror_rt) {
        BYTE *rd = *(BYTE **)(g_base + g_at[A_RENDERER]); ULONGLONG m, fog = *(ULONGLONG *)(g_base + 0x3786bd0); int i;
        g_batch_tramp(a, b, c, d); m = *(ULONGLONG *)(rd + 0x5a40);
        if (m & fog) g_mfog++; else g_mnofog++;
        for (i = 0; i < g_nm; i++) if (g_ms[i].m == m) { g_ms[i].n++; return; }
        if (i < 16) { g_ms[i].m = m; g_ms[i].n = 1; g_nm = i + 1; }
        return;
    }
    g_batch_tramp(a, b, c, d);
}
