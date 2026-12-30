/* pwr_draw.h - drawing the mirror: for which water, in which frames (included by pwr_core.c). */
static float since_draw(void) { LARGE_INTEGER q; QueryPerformanceCounter(&q); return (float)(q.QuadPart - g_last_draw_q) / (float)g_qpf; }   /* seconds */
static char d2rt_inner(void *self, void *shader, void *res, void *obj, void *tech, BYTE *rt, int type, void *re, ULONG_PTR site)
{
    LARGE_INTEGER t0, t1; LONGLONG us; char r; int j, n, slow;
    DWORD fl0 = rt ? *(DWORD *)(rt + 0x60) : 0; int nocam = re && is_water(re) ? env_prepare(self, rt) : 0;   /* other users of a mirror target keep the engine's own size */
    g_win_calls = g_win_rearm = g_win_clip = 0; g_mirror_tid = GetCurrentThreadId();
    if (re && is_water(re) && *(BYTE **)((BYTE *)re + 0x38)) g_wh = -*(float *)(*(BYTE **)((BYTE *)re + 0x38) + 0x50);
    g_cur_re = re; g_cur_obj = obj;
    if (g_only_h <= 0 && re && is_water(re) && rt && (fl0 & 0x80)) {
        float pl[4]; ((PFN_GetPlane)(*(void ***)re)[13])(re, pl); g_fr.asks++;
        /* water that is not level (a weir's spill, a waterfall): no mirror for it, and it takes no part in the choice */
        if (pl[2] < 0.999f) { static float lg; static int ln; if (lg != pl[3] && ln < 6) { lg = pl[3]; ln++; LOG(log_s("tilted water skipped: plane "); log_f(pl[0]); log_s(","); log_f(pl[1]); log_s(","); log_f(pl[2]); log_s(","); log_f(pl[3])); }
            g_mirror_tid = 0; if (nocam) *(DWORD *)(rt + 0x60) = fl0; InterlockedIncrement(&g_sel_skip); return 1; }
        /* camera below this water: there is nothing to mirror (the plane would be above the camera, seen from its back) */
        if (g_have_cam && g_cam[2] < pl[3] + 0.02f) { g_fr.selskip++; g_mirror_tid = 0; if (nocam) *(DWORD *)(rt + 0x60) = fl0; InterlockedIncrement(&g_sel_skip); return 1; }
        if (!sel_ask(re, pl[3])) { g_fr.selskip++; g_mirror_tid = 0; if (nocam) *(DWORD *)(rt + 0x60) = fl0; InterlockedIncrement(&g_sel_skip); return 1; }
        if (g_hidden) { g_fr.rateskip++; g_mirror_tid = 0; if (nocam) *(DWORD *)(rt + 0x60) = fl0; InterlockedIncrement(&g_vis_skip); return 1; }
        /* "!n N": the scene is drawn into the mirror only every Nth frame; in between the last mirror and its matrix stay */
        if (g_every > 1 && g_sel_draw > 0 && (g_pre_n % g_every) != 0) { g_mirror_tid = 0; if (nocam) *(DWORD *)(rt + 0x60) = fl0; InterlockedIncrement(&g_every_skip); return 1; }
        if (g_sel_draw > 0 && (g_sel_force || (cam_moved() && since_draw() * 66 > 1))) {   /* early ones at most 60 a second (0.9 of it: frames do not fall exactly) */
            LARGE_INTEGER q; QueryPerformanceCounter(&q); g_last_draw_q = q.QuadPart; InterlockedIncrement(&g_mo_forced);
#ifdef PWR_MEASURE
            g_mo_forced2++;
#endif
        }
        else if (S.every > 0) { if (g_sel_draw > 0 && g_pre_n - g_last_draw_n < S.every) { g_mirror_tid = 0; if (nocam) *(DWORD *)(rt + 0x60) = fl0; InterlockedIncrement(&g_rate_skip); g_fr.rateskip++; return 1; } }
        else if (S.rate > 0 && g_sel_draw > 0) { LARGE_INTEGER q; QueryPerformanceCounter(&q);
            if ((float)(q.QuadPart - g_last_draw_q) * S.rate < (float)g_qpf * 0.9f) { g_mirror_tid = 0; if (nocam) *(DWORD *)(rt + 0x60) = fl0; InterlockedIncrement(&g_rate_skip); g_fr.rateskip++; return 1; }
            g_last_draw_q = q.QuadPart; }
        if (blend_on() && g_sel_draw > 0 && g_pre_n - g_b_land < 2) { g_mirror_tid = 0; if (nocam) *(DWORD *)(rt + 0x60) = fl0; InterlockedIncrement(&g_rate_skip); g_fr.rateskip++; return 1; }
        if (g_cvar_due) cvars_apply();
        g_last_draw_n = g_pre_n; g_sel_force = 0; memcpy(g_dcam, g_cam, 12); memcpy(g_dfwd, g_fwd, 12);
        g_draw_h = pl[3]; g_draw_mark = 1; g_fr.draw = 1; blend_before_draw();
        InterlockedIncrement(&g_sel_draw);
    }
    if (g_only_h > 0 && re && is_water(re)) {   /* test: "!h HEIGHT" = only water at that height draws the mirror */
        float pl[4]; ((PFN_GetPlane)(*(void ***)re)[13])(re, pl);
        if (pl[3] - g_only_h > 0.05f || g_only_h - pl[3] > 0.05f) { g_mirror_tid = 0; if (nocam) *(DWORD *)(rt + 0x60) = fl0; InterlockedIncrement(&g_skip_h); return 1; }
    }
    if (re && is_water(re)) { int e = el_find(re, obj); if (e >= 0) { g_el[e].d2rt++; ((PFN_GetPlane)(*(void ***)re)[13])(re, g_el[e].pl); if (obj && readable(obj, 0x40)) g_el[e].objz = *(float *)((BYTE *)obj + 0x2c); } }
    QueryPerformanceCounter(&t0);
    r = g_d2rt(self, shader, res, obj, tech, rt, type, re);
    QueryPerformanceCounter(&t1);
    g_mirror_tid = 0;
#ifdef PWR_MEASURE
    if (g_draw_mark) g_ms_us += t1.QuadPart - t0.QuadPart;
#endif
    if (g_draw_mark) {   /* remember which pool entry is the water mirror and its water height (used by my_envm) */
        BYTE *arr = *(BYTE **)(g_base + g_at[A_RT2D]); int pool = rt ? *(int *)(rt + 0x2c) : -1; g_draw_mark = 0;
        if (r && arr && pool >= 0 && pool < *(int *)(g_base + g_at[A_RT2DN])) { g_tag_h = g_draw_h; g_tag_entry = arr + 0x108 * (SIZE_T)pool; }
    }
    if (g_dump_m && rt && (fl0 & 0x80)) { BYTE *arr = *(BYTE **)(g_base + g_at[A_RT2D]); int pool = *(int *)(rt + 0x2c), k; g_dump_m = 0;
        if (arr && pool >= 0) { BYTE *en = arr + 0x108 * (SIZE_T)pool; for (k = 0; k < 0x108; k += 0x20) { int q; LOG(log_s("pool entry +"); log_x((ULONG_PTR)k); log_s(":"); for (q = 0; q < 8; q++) { log_s(" "); log_f(*(float *)(en + k + 4 * q)); }); } } }
    if (g_win_calls) {
        InterlockedIncrement(&g_cam_wins); InterlockedExchangeAdd(&g_cam_calls, g_win_calls); InterlockedExchangeAdd(&g_cam_rearm, g_win_rearm);
#ifndef PWR_STATIC   /* dev log */
        EnterCriticalSection(&g_cs);
        for (j = 0, n = g_nseen4; j < n; j++) if (g_seen4[j].calls == g_win_calls && g_seen4[j].rearm == g_win_rearm && g_seen4[j].clip == g_win_clip) break;
        if (j == n && n < 24) { g_seen4[n].calls = g_win_calls; g_seen4[n].rearm = g_win_rearm; g_seen4[n].clip = g_win_clip; g_nseen4 = n + 1;
            log_s("mirror pass camera sets: "); log_i(g_win_calls); log_s(" (with clip plane active "); log_i(g_win_clip); log_s(", flag already cleared "); log_i(g_win_rearm);
            log_s(")"); log_end(); }
        LeaveCriticalSection(&g_cs);
#endif
    }
    if (nocam) *(DWORD *)(rt + 0x60) = fl0;
    us = (t1.QuadPart - t0.QuadPart) * 1000000 / g_qpf; slow = us > 300;
    InterlockedIncrement(&g_d2rt_n); if (r) InterlockedIncrement(&g_d2rt_true); if (slow) InterlockedIncrement(&g_d2rt_slow);
    InterlockedExchangeAdd64(&g_d2rt_us, us); if (us > g_d2rt_max) g_d2rt_max = us; if (g_fr.draw && slow) { g_fr.us = us; g_usr[g_usr_i & 31] = (DWORD)us; g_occr[g_usr_i & 31] = (DWORD)g_occ_calls; g_usf[g_usr_i++ & 31] = (DWORD)g_pre_n; }
#ifndef PWR_STATIC   /* dev log */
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
#endif
    return r;
}

static char my_d2rt(void *self, void *shader, void *res, void *obj, void *tech, BYTE *rt, int type, void *re)
{
    ULONG_PTR site = rva_of(__builtin_return_address(0)) - 5; char r; int water = re && is_water(re), isA;
    if (water && rt && *(int *)(rt + 0x2c) == POOL_B) {   /* the second sampler's target: the engine only creates its texture object */
        BYTE *e = pool_entry(POOL_B); DWORD fl0 = *(DWORD *)(rt + 0x60); int nocam;
        if (!e) { if (!g_b_nopool) { g_b_nopool = 1; LOG(log_s("blend: the render target pool has only "); log_i(*(int *)(g_base + g_at[A_RT2DN])); log_s(" slots, no second mirror image")); } return 1; }
        if (*(void **)(e + 0x18) && *(void **)(*(BYTE **)(e + 0x18) + 0x98)) return 1;
        nocam = env_prepare(self, rt); r = 1;
        if (nocam) { r = g_d2rt(self, shader, res, obj, tech, rt, type, re); *(DWORD *)(rt + 0x60) = fl0; }
        LOG(log_s("blend: second mirror image set up, slot "); log_i(POOL_B); log_s(" of "); log_i(*(int *)(g_base + g_at[A_RT2DN])); log_s(", object "); log_x((ULONG_PTR)*(void **)(e + 0x18)); log_s(" engine call "); log_i(nocam));
        return r;
    }
    isA = water && rt && *(int *)(rt + 0x2c) == 0 && (*(DWORD *)(rt + 0x60) & 0x80);
    g_b_drawn = 0;
    r = d2rt_inner(self, shader, res, obj, tech, rt, type, re, site);
    if (isA) {
        if (g_b_drawn) {
            BYTE *a = pool_entry(0), *b = pool_entry(POOL_B); void *da = a ? *(void **)(a + 0x18) : NULL;
            if (r && da) {
                if (da != g_b_dt[0] && blend_on()) { g_b_dt[1] = g_b_dt[0]; g_b_h[1] = g_b_h[0]; } else g_b_dt[1] = NULL;
                /* the image before was drawn for a very different view: show the new one alone */
                if (g_b_dt[1] && g_vis_back) g_b_dt[1] = NULL;   /* from before the water was hidden */
                g_vis_back = 0;
                if (g_b_dt[1] && g_mo_cos > -1.5f && (dot3(g_dfwd, g_ifwd[0]) < 2 * g_mo_cos * g_mo_cos - 1 || (g_mo_dist > 0 && dist2(g_dcam, g_icam[0]) > 4 * mo_dist() * mo_dist()))) { g_b_dt[1] = NULL; InterlockedIncrement(&g_mo_noblend); }
                memcpy(g_ifwd[1], g_ifwd[0], 12); memcpy(g_icam[1], g_icam[0], 12); memcpy(g_ifwd[0], g_dfwd, 12); memcpy(g_icam[0], g_dcam, 12);
                g_b_dt[0] = da; g_b_h[0] = g_draw_h; g_b_gap = (int)(g_pre_n - g_b_land); if (g_b_gap < 2) g_b_gap = 2; if (g_b_gap > 12) g_b_gap = 12; g_b_land = g_pre_n;
            } else { g_fr.fail = 1; if (g_b_swapped && a && b) blend_swap(a, b); }
            blend_queue((BYTE *)self);
        } else if (g_b_qframe != g_pre_n) blend_queue((BYTE *)self);
    }
    return r;
}

