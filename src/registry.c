/* Redirect the game's HKLM settings to HKCU, so no installer or admin rights
 * are needed, and always report the folder the game is really in. */
#include "mod.h"

static LONG (WINAPI *o_open)(HKEY, LPCSTR, DWORD, REGSAM, PHKEY);
static LONG (WINAPI *o_create)(HKEY, LPCSTR, PHKEY);

static HKEY redirect(HKEY root, LPCSTR sub)
{
    if (root == HKEY_LOCAL_MACHINE && sub && !_strnicmp(sub, "SOFTWARE\\SOFTWARE", 17))
        return HKEY_CURRENT_USER;
    return root;
}

static LONG WINAPI h_open(HKEY k, LPCSTR sub, DWORD opt, REGSAM sam, PHKEY out)
{
    LONG r = o_open(redirect(k, sub), sub, opt, sam, out);
    mod_log("RegOpenKeyEx %s -> %ld", sub, r);
    return r;
}

static LONG WINAPI h_create(HKEY k, LPCSTR sub, PHKEY out)
{
    return o_create(redirect(k, sub), sub, out);
}

void registry_init(void)
{
    HKEY k;
    o_open = hook_import("ADVAPI32.dll", "RegOpenKeyExA", h_open);
    o_create = hook_import("ADVAPI32.dll", "RegCreateKeyA", h_create);
    if (!RegCreateKeyA(HKEY_CURRENT_USER, "SOFTWARE\\SOFTWARE2000\\Pizza Syndicate\\Data", &k)) {
        RegSetValueExA(k, "Path", 0, REG_SZ, (const BYTE *)g_dir, lstrlenA(g_dir) + 1);
        RegCloseKey(k);
    }
}
