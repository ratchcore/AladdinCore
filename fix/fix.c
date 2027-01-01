/* AladdinFix: Proxy fuer aal.dll. Leitet alle Audio-Funktionen an aal_orig.dll weiter
   und lenkt die Registry-Zugriffe des Spiels von HKLM nach HKCU um (keine Adminrechte). */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <math.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define OUR_KEY  "Software\\AladdinRemaster\\Registry\\Software"

static FILE *g_log;
static int g_debug;

static void logf_(const char *fmt, ...) {
    va_list a;
    static int lines; if (!g_log || ++lines > 3000) return;
    va_start(a, fmt); vfprintf(g_log, fmt, a); va_end(a);
    fputc('\n', g_log); fflush(g_log);
}

static int redirect(HKEY *root, const char *sub, char *out, size_t n) {
    /* Das Spiel oeffnet den Pfad Stufe fuer Stufe: HKLM\\Software, dann relativ weiter.
       Deshalb wird schon "Software" umgebogen; alles darunter folgt von selbst. */
    if (*root != HKEY_LOCAL_MACHINE || !sub || _strnicmp(sub, "Software", 8) || (sub[8] && sub[8] != '\\')) return 0;
    snprintf(out, n, "%s%s", OUR_KEY, sub + 8);
    *root = HKEY_CURRENT_USER;
    return 1;
}

static LSTATUS WINAPI hookOpen(HKEY root, LPCSTR sub, DWORD opt, REGSAM sam, PHKEY res) {
    char buf[512];
    if (redirect(&root, sub, buf, sizeof buf)) sub = buf;
    LSTATUS s = RegOpenKeyExA(root, sub, opt, sam, res);
    if (g_debug) logf_("open %s -> %ld", sub ? sub : "", (long)s);
    return s;
}

static LSTATUS WINAPI hookCreate(HKEY root, LPCSTR sub, DWORD r, LPSTR cls, DWORD opt, REGSAM sam,
                                 const LPSECURITY_ATTRIBUTES sa, PHKEY res, LPDWORD disp) {
    char buf[512];
    if (redirect(&root, sub, buf, sizeof buf)) sub = buf;
    if (g_debug) logf_("create %s", sub ? sub : "");
    return RegCreateKeyExA(root, sub, r, cls, opt, sam, sa, res, disp);
}

static LSTATUS WINAPI hookQuery(HKEY k, LPCSTR name, LPDWORD r, LPDWORD type, LPBYTE data, LPDWORD cb) {
    LSTATUS s = RegQueryValueExA(k, name, r, type, data, cb);
    if (g_debug) logf_("query %s -> %ld", name ? name : "(default)", (long)s);
    return s;
}

#include "wide.h"

static void patch(const char *dll, const char *fn, void *hook) {
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base +
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    void *target = (void *)GetProcAddress(GetModuleHandleA(dll), fn);
    for (; d->Name; d++) {
        if (_stricmp((char *)(base + d->Name), dll)) continue;
        for (void **t = (void **)(base + d->FirstThunk); *t; t++) {
            DWORD old;
            if (*t != target) continue;
            VirtualProtect(t, sizeof *t, PAGE_READWRITE, &old);
            *t = hook;
            VirtualProtect(t, sizeof *t, old, &old);
            logf_("hook %s!%s", dll, fn);
        }
    }
}

#include <objbase.h>
#include "volume.h"
#include "mouse.h"
#include "third.h"
#include "ui.h"

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        g_log = fopen("AladdinFix.log", "w");
        SetProcessDPIAware();
        { HKEY k; if (!RegCreateKeyExA(HKEY_CURRENT_USER, OUR_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL)) RegCloseKey(k); }
        patch("ADVAPI32.dll", "RegOpenKeyExA", (void *)hookOpen);
        patch("ADVAPI32.dll", "RegCreateKeyExA", (void *)hookCreate);
        patch("ADVAPI32.dll", "RegQueryValueExA", (void *)hookQuery);
        widescreen();
        mouse_init();
        third_init();
        ui_init();
    } else if (reason == DLL_PROCESS_DETACH) sticky(0);
    return TRUE;
}
