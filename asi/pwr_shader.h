/* pwr_shader.h - the game gets the mod's water shader under its own name (included by pwr_core.c). */
/* ---- the shader ships under its own name (shadername-re.md). The game's shader cache (Engine\shadercache.pak) holds compiled
 * stock WaterVolume shaders and uses them even when the .cfx changed, so the mod's copy is WaterVolumePWR.cfx (+ .ext) and
 * every request for "WaterVolume" is answered with it: entry hook on CShaderMan::mfForName (0x50a828; the name is copied
 * to a stack buffer first thing, so a static string is safe). CREWaterVolume::mfDraw draws only when the shader's name CRC
 * equals the static at 0x378817c (CRC32 of "watervolume" = 0xc45008ab, set by a lazy initialiser): it is swapped for the
 * CRC of "watervolumepwr" (0x035a27da) whenever the stock value shows up. Both only while the mod's shader file exists. */
#define RVA_FORNAME g_at[A_FORNAME]
#define RVA_WVCRC   g_at[A_WVCRC]
static const BYTE FORNAME_ORIG[5] = { 0x48, 0x89, 0x5c, 0x24, 0x18 };
typedef void *(*PFN_ForName)(void *self, const char *name, int flags, void *res, ULONGLONG mask);
static PFN_ForName g_forname_tramp; static int g_redirect; static volatile LONG g_redir_n, g_crc_n;
/* the mod's shader files as the engine sees them (firstload-re.md): ICryPak = *(base+0x29d1710), FOpen = slot 37, FClose = 56 */
static int pak_has(const char *name)
{
    void *pak = *(void **)(g_base + g_at[A_PAK]), *f;
    if (!pak) return 0;
    f = ((void *(*)(void *, const char *, const char *, unsigned))(*(void ***)pak)[37])(pak, name, "rb", 0);
    if (!f) return 0;
    ((int (*)(void *, void *))(*(void ***)pak)[56])(pak, f); return 1;
}
static volatile LONG g_probe_ok, g_probe_fail;
static void *my_forname(void *self, const char *name, int flags, void *res, ULONGLONG mask)
{
    if (g_redirect && name) {
        static const char W[] = "watervolume"; int i = 0;
        while (W[i] && (name[i] | 0x20) == W[i]) i++;
        if (!W[i] && !name[i] && !g_probe_ok) {
            int a = pak_has("Shaders/HWScripts/CryFX/WaterVolumePWR.cfx"), b = pak_has("Shaders/WaterVolumePWR.ext");
            if (a && b) { g_probe_ok = 1; LOG(log_s("mod shader files visible to the engine at tick "); log_i(g_ticks_pub)); }
            else if (InterlockedIncrement(&g_probe_fail) <= 6) LOG(log_s("mod shader files NOT visible yet (cfx "); log_i(a); log_s(", ext "); log_i(b); log_s(") at tick "); log_i(g_ticks_pub); log_s(": stock shader for this request, caller "); log_x(rva_of(__builtin_return_address(0))));
        }
        if (!W[i] && !name[i] && g_probe_ok) { name = "WaterVolumePWR"; if (InterlockedIncrement(&g_redir_n) <= 12) LOG(log_s("shader request WaterVolume -> WaterVolumePWR, caller "); log_x(rva_of(__builtin_return_address(0))); log_s(" tick "); log_i(g_ticks_pub); log_s(" flags "); log_x((ULONG_PTR)(unsigned)flags); log_s(" mask "); log_x((ULONG_PTR)mask)); }
    }
    return g_forname_tramp(self, name, flags, res, mask);
}
static void crc_fix(void)   /* start, every frame and every tick */
{
    DWORD *p = (DWORD *)(g_base + RVA_WVCRC);
    if (g_redirect && g_probe_ok && *p == 0xc45008abu) { *p = 0x035a27dau; if (InterlockedIncrement(&g_crc_n) == 1) LOG(log_s("water draw check now accepts WaterVolumePWR")); }
}
/* the mod's pak in any folder under Mods: Vortex and people give the folder other names */
static int mod_pak_there(void)
{
    WCHAR fp[MAX_PATH * 2 + 80], *e; WIN32_FIND_DATAW fd; HANDLE h; int yes = 0;
    wcpy(fp, g_dir, L"..\\..\\Mods\\*"); e = fp + lstrlenW(fp) - 1;
    h = FindFirstFileW(fp, &fd); if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        wcpy(e, fd.cFileName, L"\\Data\\PlanarWaterReflections.pak");
        yes = GetFileAttributesW(fp) != INVALID_FILE_ATTRIBUTES;
    } while (!yes && FindNextFileW(h, &fd));
    FindClose(h); return yes;
}
static int file_there(const WCHAR *rel)
{
    WCHAR fp[MAX_PATH + 160];
    wcpy(fp, g_dir, rel);
    return GetFileAttributesW(fp) != INVALID_FILE_ATTRIBUTES;
}

