/* pwr_blend.h - the mirror's matrix, its height tag, and fading between two mirror images (included by pwr_core.c). */
/* ---- render thread: RT_SetEnvTexMatrix (0x205add8, envmatrix-re.md) writes the mirror matrix at entry+0x4c; the shader
 * parameter getter reads it from there at draw time. The shader never uses the z output of that matrix (elements 2, 6, 10,
 * 14 in the row-vector layout), so the mirror's water height goes there: water on another level sees a height that is not
 * its own and keeps the stock reflection. */
typedef void (*PFN_EnvM)(BYTE *entry); static PFN_EnvM g_envm_tramp;
static const BYTE ENVM_ORIG[5] = { 0x48, 0x8b, 0xc4, 0x55, 0x53 };
static BYTE *volatile g_tag_entry; static volatile float g_tag_h, g_tag_off;   /* g_tag_off: dev test "!z 1" = pretend the mirror is 1 m higher */ static volatile LONG g_tag_n;
/* ---- blending between mirror updates. Two mirror images: pool slot 0 (the shader's PlanarReflSampler; the engine always
 * draws into it) and slot POOL_B (PlanarReflSamplerB, never drawn by the engine once its texture exists). Before each mirror
 * draw the main thread swaps the two slots' texture objects and matrices, so the image before stays readable in slot B.
 * Each image carries its own tag in the unused z output of its matrix: z = height + 512 + 2048 * (weight * 12 + 16 * blur),
 * blur in half pixels. The tags are written on the render thread, in command order: the main thread queues the engine's own
 * "set env matrix" command (RC_SetEnvTexMatrix 0x1fcb0e0, this = renderer+0xf40) with a pointer into g_bq instead of a pool
 * entry; my_envm sees it at the two hooked call sites and applies it to whichever slot holds that texture object.
 * With blending on, mirror draws are at least 2 frames apart (the render thread runs one frame behind: a queued engine
 * matrix command must not land after the next swap). */
#define POOL_B 5
#define BQ_MAGIC 0x51425750u
typedef struct { DWORD magic; float z[2]; DWORD pad; void *dt[2]; } BlendCmd;
static BlendCmd *g_bq; static volatile LONG g_bq_i, g_b_swaps, g_b_cmds, g_b_applied;
static void *g_b_dt[2]; static float g_b_h[2]; static LONG g_b_land = -1000, g_b_qframe = -1; static int g_b_drawn, g_b_swapped, g_b_nopool;   /* [0] = newest image, [1] = the one before */
static BYTE *pool_entry(int id) { BYTE *arr = *(BYTE **)(g_base + g_at[A_RT2D]); int cnt = *(int *)(g_base + g_at[A_RT2DN]); return arr && id >= 0 && id < cnt ? arr + 0x108 * (SIZE_T)id : NULL; }
static int g_b_gap = 2;
static int blend_on(void) { return S.blend && (S.every > 1 || (S.every == 0 && S.rate > 0)) && (S.bframes == 0 || S.bframes > 1); }
static float blend_tag(float h, float w, int bl) { return h + 512.0f + 2048.0f * (float)((int)(w * 12.0f + 0.5f) + 16 * bl); }
static void blend_swap(BYTE *a, BYTE *b)
{
    void *t = *(void **)(a + 0x18); float m[16];
    *(void **)(a + 0x18) = *(void **)(b + 0x18); *(void **)(b + 0x18) = t;
    memcpy(m, a + 0x4c, 64); memcpy(a + 0x4c, b + 0x4c, 64); memcpy(b + 0x4c, m, 64);
}
/* main thread, a mirror draw is about to start */
static void blend_before_draw(void)
{
    BYTE *a = pool_entry(0), *b = pool_entry(POOL_B); void *da, *db;
    g_b_drawn = 1; g_b_swapped = 0;
    if (!a || !b) return;
    da = *(void **)(a + 0x18); db = *(void **)(b + 0x18);
    if (blend_on() && da && db && *(void **)((BYTE *)db + 0x98) && g_b_dt[0] == da) { blend_swap(a, b); g_b_swapped = 1; InterlockedIncrement(&g_b_swaps); }
}
/* main thread: this frame's tags for both images, queued in command order */
static void blend_queue(BYTE *rd)
{
    BYTE *rth = *(BYTE **)(rd + 0xf40); BlendCmd *c; float wn = 1; int bl = 0, k = (int)(g_pre_n - g_b_land);
    if (!rth || !g_bq || !g_b_dt[0]) return;
    g_b_qframe = g_pre_n; g_fr.bq = 1;
    if (blend_on() && g_b_dt[1] && f_abs(g_b_h[0] - g_b_h[1]) <= 0.02f) {
        wn = (float)(k + 1) / (S.bframes > 0 ? S.bframes : (float)g_b_gap); if (wn > 1) wn = 1;
        bl = (int)(S.bblur * 8.0f * wn * (1 - wn) + 0.5f); if (bl > 7) bl = 7;
    }
    c = g_bq + (InterlockedIncrement(&g_bq_i) & 63);
    int under = g_hidden || (g_have_cam && g_cam[2] < g_b_h[0] + 0.02f);   /* no water in view (the images are old) or camera under water: both images not shown (tag 0) */
    c->magic = 0; c->dt[0] = g_b_dt[0]; c->z[0] = blend_tag(g_b_h[0] + g_tag_off, wn, bl); c->dt[1] = g_b_dt[1]; c->z[1] = blend_tag(g_b_h[1] + g_tag_off, 1 - wn, bl); if (under) c->z[0] = c->z[1] = 0; c->magic = BQ_MAGIC;
    ((void (*)(BYTE *, void *))(void *)(g_base + g_at[A_RCENVM]))(rth, c); InterlockedIncrement(&g_b_cmds);
}
/* Measured 2026-12-28 on the PC: SetRT (0x205b688) gets the mirror's own size as depth size (caller 0xc64fb0), so the engine takes a depth
 * buffer of at least that size from its pool; it is NOT bound with the main depth buffer. 2248 binds over 95 quick mode switches: none too
 * large. Resizing in env_prepare is safe. */
/* "Reflections jump" (far hills in the mirror with or without fog; cause found 2026-12-29 with RenderDoc and a live count): the engine picks
 * the shader variant %_RT_NOZPASS (bit 40, at 0x2ea69a) for a draw list in which no object is marked for the depth pre-pass (batch flag 8 of
 * the list). For the mirror's lists that depends on which objects are in view, so turning by a few degrees switched the whole image, and
 * the variant with that bit has no fog code. The mirror's table is rd + 0x5f08 + (1 + 2 * ti) * 0x210 (0x3e21ed; 1 = first recursion):
 * [2][22] start, [2][22] end, [2][22] batch flags. The mark is set here for every list in use, on the render thread, in the command queued
 * right before the mirrored scene. */
static volatile int g_fogfix = 1; static volatile LONG g_fog_set, g_fog_clr;
static void mirror_fog(void)
{
    BYTE *rd = *(BYTE **)(g_base + g_at[A_RENDERER]); DWORD ti, *t; int k, any = 0, need = 0;
    if (!rd || (ti = *(DWORD *)(rd + 0x4bec)) > 1) return;
    t = (DWORD *)(rd + 0x5f08 + (1 + 2 * ti) * 0x210);
    for (k = 88; k < 132; k++) if (t[k]) { any = 1; if (!(t[k] & 8)) { need = 1; if (g_fogfix) t[k] |= 8; } }
    InterlockedIncrement(any && !need ? &g_fog_clr : &g_fog_set);
}
#ifdef PWR_STATIC
#define MIRROR_WIN (void)0
#else
#include "pwr_dev_measure.h"
#endif
static void my_envm(BYTE *entry)
{
    if (g_bq && entry >= (BYTE *)g_bq && entry < (BYTE *)(g_bq + 64)) {   /* our own command: tags by texture object */
        BlendCmd *c = (BlendCmd *)entry; int sl, i;
        if (c->magic == BQ_MAGIC) for (sl = 0; sl < 2; sl++) {
            BYTE *e = pool_entry(sl ? POOL_B : 0); void *dt = e ? *(void **)(e + 0x18) : NULL; float z = 0, *m;   /* an image the command does not name gets tag 0 = not shown (it still carries the tag from before the swap) */
            if (!dt) continue;
            for (i = 0; i < 2; i++) if (dt == c->dt[i]) { z = c->z[i]; InterlockedIncrement(&g_b_applied); }
            m = (float *)(e + 0x4c); m[2] = 0; m[6] = 0; m[10] = 0; m[14] = z;
        }
        return;
    }
    g_envm_tramp(entry);
    if (entry && entry == g_tag_entry) { mirror_fog(); MIRROR_WIN; float *m = (float *)(entry + 0x4c); m[2] = 0; m[6] = 0; m[10] = 0; m[14] = 0; InterlockedIncrement(&g_tag_n); }   /* tag 0 = not shown; the frame's blend command follows */
}

