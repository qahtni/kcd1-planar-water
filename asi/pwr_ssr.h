/* pwr_ssr.h - what the water shader's own reflections need besides the mirror (included by pwr_core.c). Runs on the render thread at the one place
 * where the game binds the water reflection target (0x29dbb0, only on frames with such water in view):
 *  PS slot t41: depth pyramid for the ray march from AMD FidelityFX SSSR (in the .cfx)
 *  PS slot t42: map of the sky by direction, 256 x 64 and one row with the picture size; remembers the sky seen on the screen for a while
 * If anything fails the slots stay empty; the shader then sees size 0 and uses the fog colour alone. */
#define COBJMACROS
#include <d3d11.h>
#include "kcd_ssr.h"
#include "pwr_cs.h"
#define PYR_MIPS 7
#define MAP_W 256
#define MAP_H 64
#define MAP_L 7      /* 256x64 .. 4x1 */
typedef ID3D11ShaderResourceView SRV; typedef ID3D11UnorderedAccessView UAV;
typedef struct { ID3D11Texture2D *t; SRV *all, *s[MAP_L]; UAV *u[MAP_L]; } Tex;
static struct { ID3D11Device *dev; ID3D11DeviceContext *ctx; ID3D11ComputeShader *cs[7]; ID3D11Buffer *cb; Tex pyr, map[2], pull, fill, out; ID3D11Texture2D *vt, *vr[4]; UAV *vu; ID3D11Buffer *vcb; float vh[4][VIS_N]; int vn[4]; LONG vf[4]; UINT vput, vget; UINT w, h, bw, bh; int cur, bad, bad_tick, said; LONGLONG last; float fade; } R;
static volatile LONG g_ssr_n; static volatile float g_sky_keep = 45.0f;
enum { CS_COPY, CS_HALF, CS_SKY, CS_PULL, CS_PUSH, CS_LAST, CS_VIS };
static const struct { const BYTE *p; SIZE_T n; } CSB[7] = { { copy_cs, sizeof copy_cs }, { half_cs, sizeof half_cs }, { sky_cs, sizeof sky_cs }, { pull_cs, sizeof pull_cs }, { push_cs, sizeof push_cs }, { last_cs, sizeof last_cs }, { vis_cs, sizeof vis_cs } };
static void tex_free(Tex *t)
{
    int i; for (i = 0; i < MAP_L; i++) { if (t->s[i]) ID3D11ShaderResourceView_Release(t->s[i]); if (t->u[i]) ID3D11UnorderedAccessView_Release(t->u[i]); }
    if (t->all) ID3D11ShaderResourceView_Release(t->all); if (t->t) ID3D11Texture2D_Release(t->t); memset(t, 0, sizeof *t);
}
static HRESULT tex_make(Tex *t, UINT w, UINT h, UINT mips, DXGI_FORMAT f)
{
    D3D11_TEXTURE2D_DESC d; D3D11_SHADER_RESOURCE_VIEW_DESC s; D3D11_UNORDERED_ACCESS_VIEW_DESC u; HRESULT hr; UINT i; static const FLOAT zero[4];
    memset(&d, 0, sizeof d); d.Width = w; d.Height = h; d.MipLevels = mips; d.ArraySize = 1; d.Format = f; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
    memset(&s, 0, sizeof s); s.Format = f; s.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; memset(&u, 0, sizeof u); u.Format = f; u.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
    hr = ID3D11Device_CreateTexture2D(R.dev, &d, NULL, &t->t); s.Texture2D.MipLevels = mips;
    if (SUCCEEDED(hr)) hr = ID3D11Device_CreateShaderResourceView(R.dev, (ID3D11Resource *)t->t, &s, &t->all);
    for (i = 0; i < mips && SUCCEEDED(hr); i++) {
        s.Texture2D.MostDetailedMip = i; s.Texture2D.MipLevels = 1; u.Texture2D.MipSlice = i;
        hr = ID3D11Device_CreateShaderResourceView(R.dev, (ID3D11Resource *)t->t, &s, &t->s[i]); if (SUCCEEDED(hr)) hr = ID3D11Device_CreateUnorderedAccessView(R.dev, (ID3D11Resource *)t->t, &u, &t->u[i]);
        if (SUCCEEDED(hr)) ID3D11DeviceContext_ClearUnorderedAccessViewFloat(R.ctx, t->u[i], zero); }
    return hr;
}
static void ssr_free(void)
{
    int i; tex_free(&R.pyr); tex_free(&R.map[0]); tex_free(&R.map[1]); tex_free(&R.pull); tex_free(&R.fill); tex_free(&R.out);
    for (i = 0; i < 7; i++) if (R.cs[i]) ID3D11ComputeShader_Release(R.cs[i]);
    for (i = 0; i < 4; i++) if (R.vr[i]) ID3D11Texture2D_Release(R.vr[i]);
    if (R.vu) ID3D11UnorderedAccessView_Release(R.vu);
    if (R.vt) ID3D11Texture2D_Release(R.vt);
    if (R.vcb) ID3D11Buffer_Release(R.vcb);
    if (R.cb) ID3D11Buffer_Release(R.cb); if (R.ctx) ID3D11DeviceContext_Release(R.ctx); memset(&R, 0, sizeof R);
}
/* the counters of pwr_visible.h: one row of 8 numbers, four copies to read back */
static HRESULT vis_make(ID3D11Device *dev)
{
    D3D11_TEXTURE2D_DESC d; D3D11_BUFFER_DESC b; HRESULT hr; int i;
    memset(&d, 0, sizeof d); d.Width = VIS_N; d.Height = d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_R32_UINT; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    hr = ID3D11Device_CreateTexture2D(dev, &d, NULL, &R.vt); if (SUCCEEDED(hr)) hr = ID3D11Device_CreateUnorderedAccessView(dev, (ID3D11Resource *)R.vt, NULL, &R.vu);
    d.BindFlags = 0; d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    for (i = 0; i < 4 && SUCCEEDED(hr); i++) hr = ID3D11Device_CreateTexture2D(dev, &d, NULL, &R.vr[i]);
    memset(&b, 0, sizeof b); b.ByteWidth = 336; b.Usage = D3D11_USAGE_DEFAULT; b.BindFlags = D3D11_BIND_CONSTANT_BUFFER; if (SUCCEEDED(hr)) hr = ID3D11Device_CreateBuffer(dev, &b, NULL, &R.vcb);
    return hr;
}
static int ssr_make(ID3D11Device *dev, UINT w, UINT h)
{
    HRESULT hr = S_OK; int i; D3D11_BUFFER_DESC b;
    if (R.bad) { if (R.dev == dev && R.bw == w && R.bh == h && g_ticks_pub - R.bad_tick < 150) return 0; ssr_free(); }   /* failed at this size: tried again at another one, or after 30 s */
    if (R.dev != dev) {
        ssr_free(); R.dev = dev; ID3D11Device_GetImmediateContext(dev, &R.ctx); if (!R.ctx) hr = E_FAIL;
        for (i = 0; i < 7 && SUCCEEDED(hr); i++) hr = ID3D11Device_CreateComputeShader(dev, CSB[i].p, CSB[i].n, NULL, &R.cs[i]);
        memset(&b, 0, sizeof b); b.ByteWidth = 80; b.Usage = D3D11_USAGE_DEFAULT; b.BindFlags = D3D11_BIND_CONSTANT_BUFFER; if (SUCCEEDED(hr)) hr = ID3D11Device_CreateBuffer(dev, &b, NULL, &R.cb);
        if (SUCCEEDED(hr)) hr = vis_make(dev);
        for (i = 0; i < 2 && SUCCEEDED(hr); i++) hr = tex_make(&R.map[i], MAP_W, MAP_H, 1, DXGI_FORMAT_R16G16B16A16_FLOAT);
        if (SUCCEEDED(hr)) hr = tex_make(&R.pull, MAP_W / 2, MAP_H / 2, MAP_L - 1, DXGI_FORMAT_R16G16B16A16_FLOAT);
        if (SUCCEEDED(hr)) hr = tex_make(&R.fill, MAP_W / 2, MAP_H / 2, MAP_L - 1, DXGI_FORMAT_R16G16B16A16_FLOAT);
        if (SUCCEEDED(hr)) hr = tex_make(&R.out, MAP_W, MAP_H + 1, 1, DXGI_FORMAT_R16G16B16A16_FLOAT); }
    if (SUCCEEDED(hr) && (R.w != w || R.h != h)) {
        tex_free(&R.pyr); R.w = R.h = 0; hr = tex_make(&R.pyr, (w + 63) & ~63u, (h + 63) & ~63u, PYR_MIPS, DXGI_FORMAT_R32_FLOAT);
        if (SUCCEEDED(hr)) { R.w = w; R.h = h; LOG(log_s("water reflections: depth pyramid for "); log_u(w); log_s(" x "); log_u(h)); } }
    if (FAILED(hr)) { static int said; ssr_free(); R.dev = dev; R.bad = 1; R.bad_tick = g_ticks_pub; R.bw = w; R.bh = h; if (said++ < 5) LOG(log_s("water reflections: no ray march, error "); log_x((ULONG_PTR)(DWORD)hr)); return 0; }
    return 1;
}
static void run_cs(int k, SRV *a, SRV *b, SRV *c, UAV *u, UINT w, UINT h)
{
    kcd_ssr_dispatch(R.ctx, R.cs[k], a, b, c, u, w, h);
}
static SRV *tex_srv(DWORD at) { BYTE *t = *(BYTE **)(g_base + at); SRV *v = t ? *(SRV **)(t + 0xc0) : NULL; return v && (ULONG_PTR)v > 0x10000 ? v : NULL; }
static int srv_size(SRV *z, UINT *w, UINT *h)
{
    ID3D11Resource *res = NULL; D3D11_RESOURCE_DIMENSION dim = 0; D3D11_TEXTURE2D_DESC td; ID3D11ShaderResourceView_GetResource(z, &res); if (!res) return 0;
    ID3D11Resource_GetType(res, &dim); if (dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D) ID3D11Texture2D_GetDesc((ID3D11Texture2D *)res, &td); ID3D11Resource_Release(res);
    if (dim != D3D11_RESOURCE_DIMENSION_TEXTURE2D || td.SampleDesc.Count != 1) return 0;
    *w = td.Width; *h = td.Height; return 1;
}
/* direction (world) -> clip space of the main camera: rows of V * Pr, row vector maths, from the renderer's own getters (render thread's matrices) */
static int ssr_const(BYTE *rd, float *c)
{
    float V[16], Pr[16]; int i, j, k; void **vt = *(void ***)rd; static const int COL[3] = { 0, 1, 3 }; LARGE_INTEGER q; float dt;
    ((PFN_GetM)vt[0x2c8 / 8])(rd, V); ((PFN_GetM)vt[0x2d0 / 8])(rd, Pr);
    for (k = 0; k < 3; k++) { for (i = 0; i < 3; i++) { float s = 0; for (j = 0; j < 4; j++) s += V[i * 4 + j] * Pr[j * 4 + COL[k]]; if (s != s) return 0; c[k * 4 + i] = s; } c[k * 4 + 3] = 0; }
    c[12] = (float)R.w; c[13] = (float)R.h; c[14] = MAP_W; c[15] = MAP_H;
    QueryPerformanceCounter(&q); dt = R.last && g_qpf ? (float)(q.QuadPart - R.last) / (float)g_qpf : 0; R.last = q.QuadPart;
    /* the map has 16-bit floats: the tiny loss of one frame would be rounded away, so it is taken in steps of half a second */
    R.fade += dt; c[16] = 1; if (R.fade >= 0.5f) { c[16] = g_sky_keep / (g_sky_keep + R.fade); R.fade = 0; }
    if (dt > 10) { c[16] = 0; R.fade = 0; }   /* no such water for a while (a load, a journey, a night): the old sky means nothing any more */
    c[17] = 6 * dt / (1 + 6 * dt); c[18] = c[19] = 0;   /* kept: about 1/e after g_sky_keep seconds; new colours take over within half a second */
    return 1;
}
/* c: direction -> clip x, y, w (ssr_const). Inside kcd_ssr_begin / _end. */
static void vis_run(BYTE *rd, SRV *z, const float *c)
{
    static const BYTE JX[8] = { 1, 5, 3, 7, 0, 4, 2, 6 }, JY[8] = { 3, 7, 1, 4, 6, 0, 5, 2 };
    const VisIn *v = &g_vis_in[g_vis_cur]; float V[84], Pr[16]; int i, k; UINT s; static const UINT zero[4]; D3D11_MAPPED_SUBRESOURCE m;
    while (R.vget != R.vput) {   /* finished counts, oldest first; never waits */
        s = R.vget & 3; if (FAILED(ID3D11DeviceContext_Map(R.ctx, (ID3D11Resource *)R.vr[s], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m))) break;
        for (i = 0; i < R.vn[s]; i++) vis_result(R.vh[s][i], (LONG)((const UINT *)m.pData)[i], R.vf[s]);
        ID3D11DeviceContext_Unmap(R.ctx, (ID3D11Resource *)R.vr[s], 0); R.vget++; }
    if (!S.skip || R.vput - R.vget >= 4 || v->n < 1) return;
    memset(V, 0, sizeof V); ((PFN_GetM)(*(void ***)rd)[0x2d0 / 8])(rd, Pr);
    for (k = 0; k < 3; k++) { const float *q = c + 4 * k; float l = dot3(q, q); if (!(l > 1e-6f)) return; for (i = 0; i < 3; i++) V[4 * k + i] = q[i] / l; }
    memcpy(V + 12, v->cam, 12); V[15] = (float)v->n;
    /* depth buffer = |P32| / distance - near / (far - near), whichever way round the matrix is */
    V[16] = f_abs(Pr[14]); V[17] = f_abs(Pr[10]) > 0.5f ? f_abs(Pr[10]) - 1 : f_abs(Pr[10]); if (V[17] < 0) V[17] = 0;
    V[18] = (JX[R.vput & 7] + 0.5f) / 8; V[19] = (JY[R.vput & 7] + 0.5f) / 8;
    s = R.vput & 3; R.vn[s] = v->n; R.vf[s] = v->frame;
    for (i = 0; i < v->n; i++) { memcpy(V + 20 + 8 * i, v->b[i].lo, 8); memcpy(V + 22 + 8 * i, v->b[i].hi, 8); R.vh[s][i] = V[24 + 8 * i] = v->b[i].h; }
    ID3D11DeviceContext_UpdateSubresource(R.ctx, (ID3D11Resource *)R.vcb, 0, NULL, V, 0, 0); ID3D11DeviceContext_ClearUnorderedAccessViewUint(R.ctx, R.vu, zero);
    ID3D11DeviceContext_CSSetConstantBuffers(R.ctx, 0, 1, &R.vcb); run_cs(CS_VIS, z, NULL, NULL, R.vu, 320, 184);
    ID3D11DeviceContext_CopyResource(R.ctx, (ID3D11Resource *)R.vr[s], (ID3D11Resource *)R.vt); R.vput++;
}
static int ssr_prepare(void)   /* 0 = nothing bound */
{
    BYTE *rd = *(BYTE **)(g_base + g_at[A_RENDERER]); SRV *z = *(SRV **)(g_base + g_at[A_DEPTHSRV]), *hdr = tex_srv(g_at[A_SCENETEX]), *ps[2]; ID3D11Device *dev = NULL;
    KcdSsrState saved; UINT i, w, h, hw, hh; float c[20]; int ok, nw;
    if (!rd || !z || !hdr || !srv_size(z, &w, &h) || !srv_size(hdr, &hw, &hh) || hw != w || hh != h) { static int once; if (!once) { once = 1; LOG(log_s("water reflections: depth and picture do not fit together, fog colour only")); } return 0; }
    ID3D11ShaderResourceView_GetDevice(z, &dev); if (!dev) return 0; ok = ssr_make(dev, w, h); ID3D11Device_Release(dev); if (!ok || !ssr_const(rd, c)) return 0;
    kcd_ssr_begin(R.ctx, &saved); vis_run(rd, z, c);
    ID3D11DeviceContext_UpdateSubresource(R.ctx, (ID3D11Resource *)R.cb, 0, NULL, c, 0, 0); ID3D11DeviceContext_CSSetConstantBuffers(R.ctx, 0, 1, &R.cb);
    kcd_ssr_pyramid(R.ctx, w, h, PYR_MIPS, R.cs[CS_COPY], R.cs[CS_HALF], z, R.pyr.s, R.pyr.u);
    nw = R.cur ^ 1; run_cs(CS_SKY, R.pyr.all, hdr, R.map[R.cur].all, R.map[nw].u[0], MAP_W, MAP_H); R.cur = nw;
    for (i = 0; i < MAP_L - 1; i++) run_cs(CS_PULL, i ? R.pull.s[i - 1] : R.map[nw].all, NULL, NULL, R.pull.u[i], MAP_W >> (i + 1), MAP_H >> (i + 1));
    for (i = MAP_L - 1; i-- > 0;) run_cs(CS_PUSH, R.pull.s[i], i == MAP_L - 2 ? R.pull.s[i] : R.fill.s[i + 1], NULL, R.fill.u[i], MAP_W >> (i + 1), MAP_H >> (i + 1));
    run_cs(CS_LAST, R.map[nw].all, R.fill.s[0], NULL, R.out.u[0], MAP_W, MAP_H + 1);
    kcd_ssr_end(R.ctx, &saved);
    ps[0] = R.pyr.all; ps[1] = R.out.all; ID3D11DeviceContext_PSSetShaderResources(R.ctx, 41, 2, ps); InterlockedIncrement(&g_ssr_n);
    if (!R.said) { R.said = 1; LOG(log_s("water reflections: AMD's ray march and the sky map run")); }
    return 1;
}
/* the FX_PushRenderTarget call for the water reflection target */
typedef char (*PFN_PushT)(void *rd, int slot, void *tex, void *ds, ULONGLONG a, ULONGLONG b, ULONGLONG c, ULONGLONG d);
static char my_waterpush(void *rd, int slot, void *tex, void *ds, ULONGLONG a, ULONGLONG b, ULONGLONG c, ULONGLONG d)
{
    static ID3D11DeviceContext *bound;   /* where t41 and t42 hold our textures; the immediate context, compared only */
    if (g_ready && g_ssr && g_redirect && ssr_prepare()) bound = R.ctx;
    else if (bound) { ID3D11DeviceContext *cx = NULL; ID3D11Device *dv = NULL; SRV *z = *(SRV **)(g_base + g_at[A_DEPTHSRV]);
        if (z) ID3D11ShaderResourceView_GetDevice(z, &dv); if (dv) { ID3D11Device_GetImmediateContext(dv, &cx); ID3D11Device_Release(dv); }
        if (cx) { SRV *none[2] = { NULL, NULL }; ID3D11DeviceContext_PSSetShaderResources(cx, 41, 2, none); ID3D11DeviceContext_Release(cx); bound = NULL; } }
    return ((PFN_PushT)(void *)(g_base + g_at[A_PUSHRT]))(rd, slot, tex, ds, a, b, c, d);
}
