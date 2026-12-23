/* Pizza Syndicate (Fast Food Tycoon) Modern - dsound.dll proxy that patches the game in memory.
 * The game executable on disk is never modified. */
#include "mod.h"
#include <stdarg.h>
#include <stdio.h>

char g_dir[MAX_PATH];
static HMODULE g_real;
static FILE *g_log;

void mod_log(const char *fmt, ...)
{
    va_list ap;
    if (!g_log) return;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

int cfg_int(const char *key, int def)
{
    char ini[MAX_PATH + 32];
    snprintf(ini, sizeof ini, "%s\\pizza-modern.ini", g_dir);
    return GetPrivateProfileIntA("pizza-modern", key, def, ini);
}

void cfg_save(const char *key, int value)
{
    char ini[MAX_PATH + 32], v[16];
    snprintf(ini, sizeof ini, "%s\\pizza-modern.ini", g_dir);
    snprintf(v, sizeof v, "%d", value);
    WritePrivateProfileStringA("pizza-modern", key, v, ini);
}

/* Where the main executable keeps the address of an imported function. */
static void **import_slot(const char *dll, const char *name)
{
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (void *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *d = (void *)(base +
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; d->Name; d++) {
        if (lstrcmpiA((char *)base + d->Name, dll)) continue;
        IMAGE_THUNK_DATA *n = (void *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA *f = (void *)(base + d->FirstThunk);
        for (; n->u1.AddressOfData; n++, f++) {
            if (IMAGE_SNAP_BY_ORDINAL(n->u1.Ordinal)) continue;
            if (strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(base + n->u1.AddressOfData))->Name, name)) continue;
            return (void **)&f->u1.Function;
        }
    }
    mod_log("import not found: %s!%s", dll, name);
    return NULL;
}

/* Replace an imported function. Returns the original. */
void *hook_import(const char *dll, const char *name, void *repl)
{
    void **slot = import_slot(dll, name);
    void *orig = slot ? *slot : NULL;
    if (slot && orig != repl) patch_mem((DWORD)slot, &repl, 4);
    return orig;
}

HRESULT WINAPI proxy_DirectSoundCreate(const GUID *g, void **ds, void *outer)
{
    typedef HRESULT (WINAPI *fn_t)(const GUID *, void **, void *);
    if (!g_real) {
        char p[MAX_PATH];
        UINT n = GetSystemDirectoryA(p, sizeof p - 12);
        strcpy(p + n, "\\dsound.dll");
        g_real = LoadLibraryA(p);
    }
    fn_t fn = g_real ? (fn_t)(void *)GetProcAddress(g_real, "DirectSoundCreate") : NULL;
    return fn ? fn(g, ds, outer) : (HRESULT)0x88780078; /* DSERR_NODRIVER */
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(inst);
    GetModuleFileNameA(NULL, g_dir, sizeof g_dir);
    char *s = strrchr(g_dir, '\\');
    if (s) *s = 0;
    if (cfg_int("log", 0)) {
        char p[MAX_PATH + 32];
        snprintf(p, sizeof p, "%s\\pizza-modern.log", g_dir);
        g_log = fopen(p, "w");
    }
    registry_init();
    game_init();
    return TRUE;
}
