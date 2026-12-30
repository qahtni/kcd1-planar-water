/* pwr_hot.h - interface between the permanent part (host: owns every byte the game can jump to) and the plugin logic
 * (core). Dev build: host = PWRDebug.asi, core = PWRCore.dll, reloaded when the file changes. Release build: one .asi,
 * both compiled together (pwr_core.c with -DPWR_STATIC), same code path, no reloading. */
#ifndef PWR_HOT_H
#define PWR_HOT_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define PWR_ABI 1

typedef struct PwrHost {
    int abi, generation;        /* generation: 0 = first core of this game start, +1 per reload */
    BYTE *base;                 /* WHGame.dll */
    const WCHAR *dir;           /* folder of the .asi, with the trailing backslash */
    /* One line into PWRDebug.log (the host adds the line end). */
    void (*log)(const char *line);
    /* Zeroed block that outlives reloads, found by name (size is fixed by the first call). */
    void *(*park)(const char *name, SIZE_T size);
    /* Call-site hook: `len` bytes at rva (must equal orig on the first install) become `call stub` + nops; the stub runs
     * `prefix` (plen bytes of position-independent code, may be NULL) and jumps to fn. A later call with the same name
     * only re-points the stub (atomic), the game code is not touched again. Returns 0 on failure. */
    int (*hook_call)(const char *name, ULONG_PTR rva, const BYTE *orig, int len, void *fn, const BYTE *prefix, int plen);
    /* Function-entry hook: `len` position-independent bytes at rva become `jmp stub` + nops; *tramp = the original entry. */
    int (*hook_entry)(const char *name, ULONG_PTR rva, const BYTE *orig, int len, void *fn, void **tramp);
    /* Byte patch that is restored when a later core does not ask for it again. */
    int (*patch)(const char *name, ULONG_PTR rva, const BYTE *orig, const BYTE *bytes, int len);
} PwrHost;

/* Core entry points (exported by PWRCore.dll; plain functions in the static build). init returns 0 = refuse (the host
 * then keeps the previous core). tick runs on the host's own thread every 200 ms. */
int pwr_core_init(const PwrHost *host);
void pwr_core_tick(void);
void pwr_core_shutdown(void);
#endif
