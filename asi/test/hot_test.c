/* hot_test.exe DIR WHGame.dll : offline check of the host + core reload (wine). Maps the real game DLL as an image
 * (not run), loads DIR\PWRDebug.asi (which loads DIR\PWRCore.dll), then swaps in DIR\PWRCore2.dll (built without the
 * "pre" hook) and checks: sites patched, stub re-pointed, dropped hook restored, PWR.cmd consumed. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
static unsigned char *base;
static int is_call(unsigned rva) { return base[rva] == 0xE8; }
static void *call_target(unsigned rva) { int r; memcpy(&r, base + rva + 1, 4); return base + rva + 5 + r; }
static void *stub_target(unsigned rva) { unsigned char *s = call_target(rva); int k; for (k = 0; k < 16; k++) if (s[k] == 0xFF && s[k + 1] == 0x25) break; return *(void **)(s + 24); }
static int fails;
#define CHECK(c, msg) do { if (c) printf("ok    %s\n", msg); else { printf("FAIL  %s\n", msg); fails++; } } while (0)
int main(int argc, char **argv)
{
    char p[600], q[600]; void *t1, *t2; unsigned char pre0[5]; HMODULE w; int i;
    if (argc < 3) return 2;
    w = LoadLibraryExA(argv[2], NULL, DONT_RESOLVE_DLL_REFERENCES); if (!w) { printf("FAIL  game dll not mapped\n"); return 1; }
    base = (unsigned char *)w; memcpy(pre0, base + 0xcf935a, 5);
    snprintf(p, sizeof p, "%s\\PWRDebug.asi", argv[1]);
    if (!LoadLibraryA(p)) { printf("FAIL  host did not load (%lu)\n", GetLastError()); return 1; }
    for (i = 0; i < 50 && !is_call(0x3d1106); i++) Sleep(100);
    CHECK(is_call(0x3d1106) && is_call(0x201eced) && base[0x2dfda4] == 0xE9, "first core: addef, rsr and setcam sites patched");
    CHECK(memcmp(pre0, base + 0xcf935a, 5) != 0, "first core: pre site re-pointed");
    t1 = stub_target(0x3d1106);
    snprintf(p, sizeof p, "%s\\PWR.cmd", argv[1]); { FILE *f = fopen(p, "wb"); fputs("r_ReloadShaders 1\r\n", f); fclose(f); }
    Sleep(800);
    CHECK(GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES, "PWR.cmd consumed");
    snprintf(p, sizeof p, "%s\\PWRCore2.dll", argv[1]); snprintf(q, sizeof q, "%s\\PWRCore.dll", argv[1]);
    CHECK(CopyFileA(p, q, FALSE), "core file overwritten while loaded");
    Sleep(2500);
    t2 = stub_target(0x3d1106);
    CHECK(t1 != t2, "second core: addef stub re-pointed");
    CHECK(memcmp(pre0, base + 0xcf935a, 5) == 0, "second core: dropped pre hook restored to the original bytes");
    CHECK(is_call(0x201eced) && base[0x2dfda4] == 0xE9, "second core: other sites still patched");
    printf(fails ? "%d FAILED\n" : "ALL OK\n", fails);
    fflush(stdout); TerminateProcess(GetCurrentProcess(), fails ? 1 : 0);
    return 0;
}
