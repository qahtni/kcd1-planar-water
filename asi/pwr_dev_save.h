/* pwr_dev_save.h - dev build only: load and save test saves by name (included by pwr_core.c). */
/* ---- dev: test saves by name, through the game's own save/load code (saveload-re.md; entries checked in the bytes 11-15).
 * "!load NAME" (PWR.cmd): refresh the save list (C_SaveGameManager::UpdateSaveGameDescriptions 0xf13bd0), find the save
 * whose file name is NAME[.whs] in playlines 0..6 (vector of SaveDesc* at mgr+8+pl*0x38, file name CryString at desc+0x60)
 * and call C_UISaveLoad::LoadSaved(uisl, pl, idx) 0x11514a8 (what the load menu calls; it posts the load itself).
 * "!save": clear the save locks (0xf097e8) and PPM::RequestSave(core, 2 = manual, -1, NULL) 0xf08574 -> saveNNN.whs.
 * Both first switch the save root to the test folder (console sys_user_subfolder pwrtest, at once), so the user's real
 * saves are neither listed nor written. Runs on the game's main thread from the camera hook (called every frame). */
typedef void (*PFN_Exec3)(void *con, const char *cmd, int silent, int deferred);
static volatile LONG g_sl_req; static char g_sl_name[80];
static void sl_run(int req)
{
    BYTE *fw = *(BYTE **)(g_base + 0x34ffd10), *core, *mgr, *uim = *(BYTE **)(g_base + 0x2f77888); void *uisl, *con = *(void **)(g_base + g_at[A_CONSOLE]); int pl, n = 0;
    if (!fw || !con || !readable(fw, 0x58) || !(core = *(BYTE **)(fw + 0x50)) || !readable(core, 0x80) || !(mgr = *(BYTE **)(core + 0x28)) || !readable(mgr, 0x1c0)) { LOG(log_s("save tool: game framework not ready")); return; }
    ((PFN_Exec3)(*(void ***)con)[35])(con, "sys_user_subfolder pwrtest", 1, 0);
    ((void (*)(BYTE *))(void *)(g_base + 0xf13bd0))(mgr);
    if (req == 2) {
        int r; ((void (*)(BYTE *))(void *)(g_base + 0xf097e8))(core);
        r = ((char (*)(BYTE *, int, int, const char *))(void *)(g_base + 0xf08574))(core, 2, -1, NULL);
        LOG(log_s("save tool: manual save requested, accepted "); log_i(r & 0xff); log_s(" (playline "); log_i(*(int *)(mgr + 0x1b0)); log_s(")")); return;
    }
    uisl = uim && readable(uim, 0x38) ? *(void **)(uim + 0x30) : NULL;
    for (pl = 0; pl < 7; pl++) {
        BYTE **b = *(BYTE ***)(mgr + 8 + pl * 0x38), **e = *(BYTE ***)(mgr + 8 + pl * 0x38 + 8); int idx;
        if (!b || e <= b || !readable(b, (SIZE_T)((BYTE *)e - (BYTE *)b))) continue;
        for (idx = 0; b + idx < e; idx++, n++) {
            BYTE *d = b[idx]; const char *fn = d && readable(d, 0x68) ? *(const char **)(d + 0x60) : NULL; char nm[90]; int k = 0;
            if (!fn || !readable(fn, 4)) continue;
            while (g_sl_name[k] && k < 79) { nm[k] = g_sl_name[k]; k++; }
            nm[k] = 0;
            if (!ini_is(fn, nm)) { memcpy(nm + k, ".whs", 5); if (!ini_is(fn, nm)) continue; }
            if (!uisl) { LOG(log_s("save tool: no save/load UI object")); return; }
            LOG(log_s("save tool: loading "); log_s(fn); log_s(" (playline "); log_i(pl); log_s(", index "); log_i(idx); log_s(")"));
            /* The menu's own Continue action (flowgraph MM_SelectContinuePlayline: LoadLastSavedGame, then hides the main
             * menu) loads the save with the largest save time (desc+0x10) and does not refresh the list first: give the
             * wanted save the largest time in memory, let it search all playlines (uisl+0x2b = 0), start the action. A
             * direct LoadSaved(uisl, pl, idx) 0x11514a8 also loads, but from the main menu the menu stays on screen. */
            *(LONGLONG *)(d + 0x10) = 0x7fffffff00000000LL; *((BYTE *)uisl + 0x2b) = 0;
            ((PFN_Exec3)(*(void ***)con)[35])(con, "#UIAction.StartAction(\"MM_SelectContinuePlayline\", {})", 1, 1); return;
        }
    }
    LOG(log_s("save tool: no save named "); log_s(g_sl_name); log_s(" among "); log_i(n); log_s(" saves in the test folder"));
}
