/* pwr_dev.h - dev build only: PWR.cmd commands, test modes and the counters in the log (included by pwr_core.c). */
/* ---- PWR.cmd: console command lines (IConsole = *(base+0x29d1768), vtable slot 35 ExecuteString(cmd, silent, deferred):
 * deferred = runs on the main thread in the next console update). The file is deleted once read. ---- */
typedef void (*PFN_Exec)(void *con, const char *cmd, int silent, int deferred);
/* "!reload": shader hot reload (hotreload-shader.md). The engine re-parses every .cfx whose source CRC changed when
 * r_ReloadShaders (int at 0x3786e04, CONST+CHEAT so written directly) is 1 at the next BeginFrame on the main thread.
 * The changed source is a loose file under Data\Shaders\...: sys_PakPriority (int at 0x29c8ca0, stock 2 = paks only)
 * is set to 0 (disk first) for 5 s around the reload, then put back. */
#define RVA_RELOADSHADERS 0x3786e04u
#define RVA_PAKPRIORITY   0x29c8ca0u
static int g_pakprio_restore = -1, g_pakprio_ticks;
static void shader_reload(void)
{
    int *pp = (int *)(g_base + RVA_PAKPRIORITY), *rs = (int *)(g_base + RVA_RELOADSHADERS);
    if (g_pakprio_ticks <= 0) g_pakprio_restore = *pp;
    *pp = 0; g_pakprio_ticks = 25; *rs = 1;
    LOG(log_s("shader reload requested (sys_PakPriority "); log_i(g_pakprio_restore); log_s(" -> 0 for 5 s, r_ReloadShaders = 1)"));
}
static void shader_reload_tick(void)
{
    if (g_pakprio_ticks > 0 && --g_pakprio_ticks == 0) {
        *(int *)(g_base + RVA_PAKPRIORITY) = g_pakprio_restore;
        LOG(log_s("shader reload: sys_PakPriority back to "); log_i(g_pakprio_restore); log_s(", r_ReloadShaders now "); log_i(*(int *)(g_base + RVA_RELOADSHADERS)));
    }
}
static volatile LONG g_occ_mode = 1, g_occ_hits; LONG g_occ_node __attribute__((used));
#define BATCH_LOG do { int k; log_s(" | batches "); log_i(g_bs[0]); log_s(" nofog bit "); log_i(g_bs[1]); log_s(" bit20 "); log_i(g_bs[2]); log_s(" fog on "); log_i(g_bs[3]); log_s(" obj "); log_i(g_bs[4]); log_s(" ti1 "); log_i(g_bs[5]); log_s(" pf2 "); log_x((DWORD)g_bs[6]); log_s(" tipf "); log_x((DWORD)g_bs[7]); log_s(" | mask with fog "); log_i(g_mfog); log_s(" without "); log_i(g_mnofog); log_s(" fogbit "); log_x((ULONG_PTR)*(ULONGLONG *)(g_base + 0x3786bd0)); for (k = 0; k < g_nm; k++) { log_s(" "); log_x((ULONG_PTR)g_ms[k].m); log_s(":"); log_i(g_ms[k].n); } g_mfog = g_mnofog = g_nm = 0; for (k = 0; k < 8; k++) g_bs[k] = 0; } while (0)
static void cmd_poll(void)
{
    WCHAR fp[MAX_PATH + 32]; HANDLE h; char tx[2048], *p, *e; DWORD rd = 0; void *con;
    wcpy(fp, g_dir, L"PWR.cmd");
    h = CreateFileW(fp, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    ReadFile(h, tx, sizeof tx - 1, &rd, NULL); CloseHandle(h); tx[rd] = 0;
    if (!DeleteFileW(fp)) { SetFileAttributesW(fp, FILE_ATTRIBUTE_NORMAL); if (!DeleteFileW(fp)) return; }   /* cannot be deleted: it would run again on every look */
    con = *(void **)(g_base + g_at[A_CONSOLE]);
    for (p = tx; *p; p = e) {
        for (e = p; *e && *e != '\r' && *e != '\n'; e++) ;
        while (*e == '\r' || *e == '\n') *e++ = 0;
        while (*p == ' ') p++;
        if (!*p) continue;
        if (p[0] == '!' && p[1] == 'l' && p[2] == 'o' && p[3] == 'a' && p[4] == 'd') { const char *q = p + 5; int k = 0; while (*q == ' ') q++; while (*q && *q != ' ' && k < 79) g_sl_name[k++] = *q++; g_sl_name[k] = 0; g_sl_req = 1; LOG(log_s("cmd: load save "); log_s(g_sl_name)); continue; }
        if (p[0] == '!' && p[1] == 's' && p[2] == 'a' && p[3] == 'v' && p[4] == 'e') { g_sl_req = 2; LOG(log_s("cmd: save")); continue; }
        if (p[0] == '!' && p[1] == 's') { const char *q = p + 2; int v[2] = { 0, 0 }, k;
            for (k = 0; k < 2; k++) { while (*q == ' ') q++; while (*q >= '0' && *q <= '9') v[k] = v[k] * 10 + (*q++ - '0'); }
            if (v[0] > 15 && v[1] > 15) { g_size_w = v[0]; g_size_h = v[1]; g_size_req = 1; g_size_manual = 1; } else g_size_log = 1;
            LOG(log_s("cmd: mirror texture size request "); log_i(v[0]); log_s(" "); log_i(v[1])); continue; }
        if (p[0] == '!' && p[1] == 'n' && p[2] != 'f') { int v = 0; const char *q = p + 2; while (*q == ' ') q++; while (*q >= '0' && *q <= '9') v = v * 10 + (*q++ - '0'); g_every = v > 1 ? v : 1; LOG(log_s("cmd: mirror every Nth frame, N = "); log_i((int)g_every)); continue; }
        if (p[0] == '!' && p[1] == 'o' && p[2] == 'c') { int v = p[4] == ' ' ? p[5] - '0' : p[4] - '0'; if (v < 0 || v > 2) v = 1; g_occ_mode = v; g_occ_node = v == 2; LOG(log_s("cmd: mirror occlusion mode "); log_i(v)); continue; }
        if (p[0] == '!' && p[1] == 'u' && p[2] == 's') { int k; LOG(log_s("last mirror draws (frame:us:occlusion tests so far):"); for (k = 0; k < 32; k++) { int j = (g_usr_i + k) & 31; log_s(" "); log_u(g_usf[j] % 1000); log_s(":"); log_u(g_usr[j]); log_s(":"); log_u(g_occr[j] % 100000); }); continue; }
        if (p[0] == '!' && p[1] == 'a' && p[2] == 'n') { g_an_left = 300; g_us_avg = 0; LOG(log_s("cmd: anomaly budget reset")); continue; }
        if (p[0] == '!' && p[1] == 'p' && p[2] == 'k') { const char *q = p + 3; while (*q == ' ') q++; g_pick_h = ini_num(q, 0); LOG(log_s("cmd: level forced to "); log_f(g_pick_h)); continue; }
        if (p[0] == '!' && p[1] == 'h' && p[2] == 'y') { const char *q = p + 3; while (*q == ' ') q++; g_hy_m = ini_num(q, 0); while (*q && *q != ' ') q++; g_hy_hold = (int)ini_num(q, 0); LOG(log_s("cmd: level choice margin "); log_f(g_hy_m); log_s(" m, hold "); log_i(g_hy_hold); log_s(" frames")); continue; }
        if (p[0] == '!' && p[1] == 'm' && p[2] == 'o') { const char *q = p + 3; float a, d; while (*q == ' ') q++; a = ini_num(q, 0); while (*q && *q != ' ') q++; d = ini_num(q, 0);
            if (a > 0) { float r = a * 0.0174533f; g_mo_cos = 1 - r * r / 2 + r * r * r * r / 24; } else g_mo_cos = -2.0f;
            g_mo_dist = d; LOG(log_s("cmd: motion update: angle "); log_f(a); log_s(" deg (cos "); log_f(g_mo_cos); log_s("), distance "); log_f(d)); continue; }
        if (p[0] == '!' && p[1] == 'z') { g_tag_off = ini_num(p + 2, 0); LOG(log_s("cmd: mirror height tag offset "); log_f(g_tag_off)); continue; }
        if (p[0] == '!' && p[1] == 'f') { void *sh = g_water_sh; if (sh && readable(sh, 0xf0)) { LOG(log_s("cmd: forced reparse, shader "); log_x((ULONG_PTR)sh); log_s(" source crc was "); log_x(*(DWORD *)((BYTE *)sh + 0xec))); *(DWORD *)((BYTE *)sh + 0xec) = 0; shader_reload(); } else LOG(log_s("cmd: no PWR shader known")); continue; }
        if (p[0] == '!' && p[1] == 'm') { g_dump_m = 1; continue; }
        if (p[0] == '!' && p[1] == 'n' && p[2] == 'f') { g_fogfix = p[3] == ' ' ? p[4] != '0' : p[3] != '0'; LOG(log_s("cmd: mirror passes without the depth pre-pass mark: "); log_u((ULONGLONG)InterlockedExchange(&g_fog_set, 0)); log_s(" clear "); log_u((ULONGLONG)InterlockedExchange(&g_fog_clr, 0)); log_s(", fix now "); log_i(g_fogfix); BATCH_LOG); continue; }
        if (p[0] == '!' && p[1] == 's' && p[2] == 'r') { g_ssr = p[3] == ' ' ? p[4] != '0' : p[3] != '0'; LOG(log_s("cmd: ray march "); log_i(g_ssr)); continue; }
        if (p[0] == '!' && p[1] == 'g' && p[2] == 'c') { g_ts_req = 3; continue; }
        if (p[0] == '!' && p[1] == 't' && (p[2] == 's' || p[2] == 'd')) { g_ts_req = p[2] == 's' ? 1 : 2; LOG(log_s("cmd: ti snapshot/diff")); continue; }
        if (p[0] == '!' && p[1] == 'p' && p[2] == 'i') { g_pi_dump = 1; LOG(log_s("cmd: dump pass info")); continue; }
        if (p[0] == '!' && p[1] == 'p' && p[2] == 'f') { const char *q = p + 3; int off = 0; DWORD m = 0; while (*q == ' ') q++; while (*q >= '0' && *q <= '9') off = off * 10 + (*q++ - '0'); while (*q == ' ') q++;
            for (; *q; q++) { int d = *q >= '0' && *q <= '9' ? *q - '0' : (*q | 0x20) >= 'a' && (*q | 0x20) <= 'f' ? (*q | 0x20) - 'a' + 10 : -1; if (d < 0) break; m = m * 16 + (DWORD)d; }
            g_pf_mask = m; g_pf_off = off; LOG(log_s("cmd: mirror pass flags: clear "); log_x((ULONG_PTR)m); log_s(" at pass info +"); log_i(off)); continue; }
        if (p[0] == '!' && p[1] == 'p' && p[2] == 'a' && p[3] == 'k') { const char *q = p + 4; while (*q == ' ') q++; LOG(log_s("cmd: pak file "); log_s(q); log_s(" visible = "); log_i(pak_has(q))); continue; }
        if (p[0] == '!' && p[1] == 'h') { const char *q = p + 2; float iv = 0, sc = 1; while (*q == ' ') q++;
            while (*q >= '0' && *q <= '9') iv = iv * 10 + (float)(*q++ - '0');
            if (*q == '.') { q++; while (*q >= '0' && *q <= '9') { sc *= 0.1f; iv += sc * (float)(*q++ - '0'); } }
            g_only_h = iv; LOG(log_s("cmd: mirror only for water height "); log_f(iv)); continue; }
        if (p[0] == '!') { if (p[1] == 'r') shader_reload(); else LOG(log_s("cmd: unknown plugin command: "); log_s(p)); continue; }
        if (!con) { LOG(log_s("cmd: no console yet, dropped: "); log_s(p)); continue; }
        ((PFN_Exec)(*(void ***)con)[35])(con, p, 0, 1);
        LOG(log_s("cmd: "); log_s(p));
    }
}

static void clipmode_poll(void)
{   /* PWRDebug.clipmode: first char 0 = no clip, 1 = engine plane, 2 = flipped for reverse depth, "x A B C" custom; absent = 1 */
    WCHAR fp[MAX_PATH + 32]; HANDLE h; char c = 'd', tx[64]; DWORD rd = 0; int m; float v[3] = { -0.3f, 1, 0.12f };
    wcpy(fp, g_dir, L"PWRDebug.clipmode");
    h = CreateFileW(fp, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { ReadFile(h, tx, 63, &rd, NULL); CloseHandle(h); if (rd) c = tx[0]; }
    tx[rd < 64 ? rd : 63] = 0;
    m = c >= '0' && c <= '2' ? c - '0' : c == 'x' ? 3 : 4;   /* no file = the corrected plane, y -0.3 1 0.12 */
    if (m >= 3 && c != 'd') {   /* "x A B C": plane' = A*P + B*w + C*z (reverse depth only) */
        const char *q = tx + 1; int i;
        for (i = 0; i < 3; i++) {
            float sg = 1, iv = 0, sc = 1; while (*q == ' ' || *q == '\t') q++;
            if (*q == '-') { sg = -1; q++; } else if (*q == '+') q++;
            while (*q >= '0' && *q <= '9') iv = iv * 10 + (float)(*q++ - '0');
            if (*q == '.') { q++; while (*q >= '0' && *q <= '9') { sc *= 0.1f; iv += sc * (float)(*q++ - '0'); } }
            v[i] = sg * iv;
        }
    }
    if (m != g_clipmode || (m >= 3 && (v[0] != g_ca || v[1] != g_cb || v[2] != g_cc))) {
        if (m >= 3) { g_ca = v[0]; g_cb = v[1]; g_cc = v[2]; }
        g_clipmode = m; g_rsr_baked = 0; g_rsr_rev = 0; g_diag = 1;
        LOG(log_s("clip mode "); log_i(m); if (m >= 3) { log_s(" A "); log_f(g_ca); log_s(" B "); log_f(g_cb); log_s(" C "); log_f(g_cc); });
    }
}

/* ---- dev test: main-view occlusion results in the mirror pass (viewdist-re.md part 4). "!occ 0" stock, 1 = count,
 * 2 = objects and scene-tree nodes are never "occluded" while the mirror is drawn (pass info +1 = recursion level). ---- */
static const BYTE OCC_ORIG[5] = { 0x48, 0x89, 0x5c, 0x24, 0x08 };
static const BYTE OCCNODE_ORIG[8] = { 0x48, 0x83, 0xbb, 0xa8, 0x00, 0x00, 0x00, 0x00 };
typedef char (*PFN_Occ)(void *a, void *b, void *c, void *d, void *e, void *f, BYTE *pi);
static PFN_Occ g_occ_tramp;
static char my_occ(void *a, void *b, void *c, void *d, void *e, void *f, BYTE *pi)
{
    char r;
    if (!pi || !pi[1] || !g_occ_mode) return g_occ_tramp(a, b, c, d, e, f, pi);
    InterlockedIncrement(&g_occ_calls);
    if (g_occ_mode == 2) return 0;
    r = g_occ_tramp(a, b, c, d, e, f, pi); if (r) InterlockedIncrement(&g_occ_hits);
    return r;
}
/* replaces "cmp qword [rbx+0xa8],0" at 0x22e1eb (rdi = pass info); ZF set = the node skips its occlusion test */
__attribute__((naked, used)) static void occ_node_stub(void)
{
    __asm__("cmpl $0, g_occ_node(%rip)\n je 1f\n cmpb $0, 1(%rdi)\n je 1f\n cmp %eax, %eax\n ret\n1: cmpq $0, 0xa8(%rbx)\n ret");
}
static void el_log(void)
{
    int i;
    for (i = 0; i < g_nel; i++)
        LOG(log_s("element "); log_i(i); log_s(": re "); log_x((ULONG_PTR)g_el[i].re); log_s(" obj "); log_x((ULONG_PTR)g_el[i].obj); log_s(" asks "); log_u((ULONGLONG)g_el[i].d2rt); log_s(" scene draws "); log_u((ULONGLONG)g_el[i].rsr);
            log_s(" plane "); log_f(g_el[i].pl[0]); log_s(","); log_f(g_el[i].pl[1]); log_s(","); log_f(g_el[i].pl[2]); log_s(","); log_f(g_el[i].pl[3]);
            log_s(" clipP "); log_f(g_el[i].P[0]); log_s(","); log_f(g_el[i].P[1]); log_s(","); log_f(g_el[i].P[2]); log_s(","); log_f(g_el[i].P[3]); log_s(" box "); { BYTE *pp = g_el[i].re ? *(BYTE **)((BYTE *)g_el[i].re + 0x38) : NULL; int k; if (pp && readable(pp, 0x48)) for (k = 0; k < 6; k++) { log_f(*(float *)(pp + 0x2c + 4 * k)); log_s(k == 2 ? " .. " : " "); } });
}
static void dev_tick(void)   /* every 200 ms */
{
    cmd_poll(); shader_reload_tick();
    if (InterlockedExchange(&g_sel_log, 0)) { int k; ANOM(log_s("plane choice changed to height "); log_f(g_sel_new); for (k = 0; k < g_snap_n; k++) { log_s(" | h "); log_f(g_snap[k].h); log_s(" d2 "); log_f(g_snap[k].dist); log_s(" n "); log_i(g_snap[k].n); }); }
    if (g_ticks % 5 == 0) clipmode_poll();
    if (g_ticks % 50 == 25) { el_log(); LOG(log_s("plane choice: height "); log_f(g_sel_h); log_s(" valid "); log_i(g_sel_valid); log_s(" changes "); log_u((ULONGLONG)g_sel_changes);
        log_s(" draws "); log_u((ULONGLONG)g_sel_draw); log_s(" skipped "); log_u((ULONGLONG)g_sel_skip); log_s(" tagged "); log_u((ULONGLONG)g_tag_n); log_s(" blend swaps "); log_u((ULONGLONG)g_b_swaps); log_s(" cmds "); log_u((ULONGLONG)g_b_cmds); log_s(" applied "); log_u((ULONGLONG)g_b_applied); log_s(" cam "); log_f(g_cam[0]); log_s(","); log_f(g_cam[1]); log_s(","); log_f(g_cam[2])); }
    if (g_ticks % 25 == 0) {   /* fps over the last 5 s (EF_Preprocess runs once per frame) and the mean mirror pass time */
        static LONGLONG q0, n0, u0, d0; LARGE_INTEGER q; LONGLONG n = g_pre_n, u = g_d2rt_us, dn = g_sel_draw; QueryPerformanceCounter(&q);
        if (q0 && q.QuadPart > q0) { LOG(log_s("fps "); log_f((float)((double)(n - n0) * (double)g_qpf / (double)(q.QuadPart - q0)));
            log_s(" mirror draws/s "); log_f((float)((double)(dn - d0) * (double)g_qpf / (double)(q.QuadPart - q0)));
            log_s(" mirror us/frame "); log_f(n > n0 ? (float)(u - u0) / (float)(n - n0) : 0);
            log_s(" us/draw "); log_f(dn > d0 ? (float)(u - u0) / (float)(dn - d0) : 0);
            log_s(" | mirror occlusion tests "); log_u((ULONGLONG)InterlockedExchange(&g_occ_calls, 0)); log_s(" occluded "); log_u((ULONGLONG)InterlockedExchange(&g_occ_hits, 0)); log_s(" mode "); log_i(g_occ_mode);
            log_s(" | worst view change since the shown mirror: cos "); log_f(g_stale_min); log_s(" dist "); log_f(sqrt_f(g_stale_dmax)); log_s(" forced draws "); log_u((ULONGLONG)InterlockedExchange(&g_mo_forced, 0)); log_s(" unblended "); log_u((ULONGLONG)InterlockedExchange(&g_mo_noblend, 0)); g_stale_min = 1.0f; g_stale_dmax = 0); }
        q0 = q.QuadPart; n0 = n; u0 = u; d0 = dn;
    }
    if (g_ticks % 50 == 0)
        LOG(log_s("count: surface AddEf "); log_u((ULONGLONG)g_addef_n); log_s(", EF_Preprocess calls "); log_u((ULONGLONG)g_pre_n); log_s(" items "); log_u((ULONGLONG)g_pre_items);
            log_s(", D2RT calls "); log_u((ULONGLONG)g_d2rt_n); log_s(" true "); log_u((ULONGLONG)g_d2rt_true); log_s(" slow(>0.3ms) "); log_u((ULONGLONG)g_d2rt_slow);
            log_s(" total us "); log_u((ULONGLONG)g_d2rt_us); log_s(" max us "); log_u((ULONGLONG)g_d2rt_max); 
            log_s(", mirror binds "); log_u((ULONGLONG)g_push_n); log_s(" too large "); log_u((ULONGLONG)g_push_bad);
            log_s(", fixes nocam "); log_u((ULONGLONG)g_fix_nocam); log_s(" update "); log_u((ULONGLONG)g_fix_upd);
            log_s(", mirror passes "); log_u((ULONGLONG)g_cam_wins); log_s(" camera sets "); log_u((ULONGLONG)g_cam_calls); log_s(" re-armed "); log_u((ULONGLONG)g_cam_rearm);
            log_s(", scene reflections "); log_u((ULONGLONG)g_rsr_n); log_s(" clip baked "); log_u((ULONGLONG)g_rsr_baked); log_s(" reverse-depth "); log_u((ULONGLONG)g_rsr_rev));
}
static void dev_hooks(void)
{
    if (!H->hook_entry("batch", 0x2ea2b8, PUSH_ORIG, 7, (void *)my_batch, (void **)&g_batch_tramp)) LOG(log_s("batch hook failed"));
    if (!H->hook_entry("push", 0x2dce60, PUSH_ORIG, 7, (void *)my_push, (void **)&g_push_tramp)) LOG(log_s("push hook failed"));
    if (!H->hook_entry("occ", 0x330ad8, OCC_ORIG, 5, (void *)my_occ, (void **)&g_occ_tramp)) LOG(log_s("occlusion test hook failed"));
    if (!H->hook_call("occnode2", 0x22e1eb, OCCNODE_ORIG, 8, (void *)occ_node_stub, NULL, 0)) LOG(log_s("scene-tree occlusion hook failed"));
}
static void dev_shutdown(void) { if (g_pakprio_ticks > 0) *(int *)(g_base + RVA_PAKPRIORITY) = g_pakprio_restore; }
