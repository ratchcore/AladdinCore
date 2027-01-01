/* Maus in den Menues und verschiebbares Fenster.
   Das Spiel zeichnet Menueeintraege mit item(text, y, index, ausgewaehlt); wir merken uns
   diese Eintraege und uebersetzen Zeigen/Klicken in die Tasten, die das Spiel kennt.
   Koordinaten im Spiel: 320 x 240 (Hoehe), unabhaengig von der Aufloesung. */
typedef struct { int y, idx, sel, side, x; DWORD seen, id; } Item;  /* side: 0 mittig, 1 links, 2 rechts, 3 Optionsmenue */
static Item g_items[24];
static CRITICAL_SECTION g_lock;
static int g_window_mode;
static volatile DWORD g_menu_seen;
static int playing(void);
static void show_cursor(void);
static void play_keys(BYTE *state);
/* Gehoert die Maus dem Spiel? 0 = frei seit dem Raustabben, 2 = Klick zum Einfangen noch gedrueckt */
static volatile int g_grab = 1;


typedef void (__cdecl *item_fn)(const char *, int, int, int);
typedef void (__cdecl *text_fn)(const char *, int, int, int, int, int, int, int, int);
static item_fn real_item;
static text_fn real_text;

typedef void (__cdecl *pair_fn)(const char *, int, int, int, int, int);
typedef int (__cdecl *video_fn)(const char *);
static pair_fn real_pair;
static video_fn real_video;

static void menu_ready(void) {
    static int done;
    if (done) return;
    done = 1;
    /* Dem Launcher melden: das Startmenue steht, die Ladeanimation kann weg */
    HANDLE e = OpenEventA(EVENT_MODIFY_STATE, FALSE, "Local\\AladdinRemasterMenu");
    if (e) { SetEvent(e); CloseHandle(e); }
}

static DWORD g_item_id;      /* Kennung des Textes, damit ein Eintrag beim Scrollen der Liste wiedererkannt wird */
static void remember(int y, int idx, int sel, int side, int x) {
    DWORD now = GetTickCount();
    int i, slot = 0, same = 0;
    menu_ready();
    show_cursor();
    EnterCriticalSection(&g_lock);
    for (i = 0; i < 24; i++) {
        if (g_items[i].y == y && g_items[i].idx == idx && g_items[i].side == side) { slot = i; same = 1; break; }
        if (g_items[i].seen < g_items[slot].seen) slot = i;
    }
    g_items[slot].y = y; g_items[slot].idx = idx; g_items[slot].sel = sel;
    g_items[slot].side = side;
    if (!same || now - g_items[slot].seen > 16) { g_items[slot].x = x; g_items[slot].id = g_item_id; }      /* zweite Spalte derselben Zeile zaehlt nicht */
    g_items[slot].seen = now;
    g_menu_seen = now;
    LeaveCriticalSection(&g_lock);
}

static void __cdecl hookItem(const char *s, int y, int idx, int sel) {
    remember(y, idx, sel, 0, 0);
    real_item(s, y, idx, sel);
}

/* zweite Art von Eintraegen: nebeneinander (flags&1 = rechte Seite) */
static void __cdecl hookPair(const char *s, int y, int idx, int sel, int flags, int extra) {
    remember(y, idx, sel, 1 + (flags & 1), 0);
    real_pair(s, y, idx, sel, flags, extra);
}

static volatile int g_in_video;

/* Intros vor dem ersten Menue ueberspringen; spaetere Zwischensequenzen laufen normal */
static int __cdecl hookVideo(const char *file) {
    if (!g_menu_seen) { logf_("intro uebersprungen: %s", file); return 0; }
    g_in_video = 1;
    int r = real_video(file);
    g_in_video = 0;
    return r;
}

/* Nur fuer die Fehlersuche: jeden neuen Text einmal protokollieren */
static void __cdecl hookText(const char *s, int y, int r, int g, int b, int x, int a, int c, int d) {
    static char last[64][48]; static int n;
    if (g_debug && s && (DWORD)s > 0x10000) {
        char key[48]; int i;
        snprintf(key, sizeof key, "%.30s|%d|%d", s, y, x);
        for (i = 0; i < 64; i++) if (!strcmp(last[i], key)) break;
        if (i == 64) {
            strcpy(last[n++ % 64], key);
            logf_("text %p '%s' y=%d x=%d rgb=%d,%d,%d %d,%d,%d", __builtin_return_address(0), s, y, x, r, g, b, a, c, d);
        }
    }
    real_text(s, y, r, g, b, x, a, c, d);
}

/* Optionsmenues zeichnen ueber eine eigene Textfunktion: y steht direkt drin,
   der gewaehlte Eintrag ist hell (128), die anderen dunkel (64). Oben steht der Titel. */
typedef void (__cdecl *str_fn)(int, int, int, int, int, int, int, int, int, int);
static str_fn real_str;
static void __cdecl hookStr(int a, int b, int y, int scale, int r, int g, int bl, int h, int i, int j) {
    const char *c = (const char *)a;
    for (g_item_id = 2166136261u; a > 0x10000 && *c; c++) g_item_id = (g_item_id ^ (BYTE)*c) * 16777619u;
    remember(y, y, r >= 128, 3, b);
    g_item_id = 0;
    if (g_debug) {   /* Fehlersuche: jede Aenderung eines Eintrags */
        static struct { int y, b, r; } last[32]; static int n;
        int k = 0;
        while (k < n && last[k].y != y) k++;
        if (k == n && n < 32) n++;
        if (k < 32 && (last[k].b != b || last[k].r != r)) {
            last[k].y = y; last[k].b = b; last[k].r = r;
            logf_("%lu option %p a=%x y=%d x=%d hell=%d", GetTickCount() % 100000, __builtin_return_address(0), a, y, b, r);
        }
    }
    real_str(a, b, y, scale, r, g, bl, h, i, j);
}

/* Namenseingabe: die drei Buchstaben werden einzeln gezeichnet */
typedef void (__cdecl *letter_fn)(int, int, int, int, int, int);
static letter_fn real_letter;
static volatile DWORD g_name_seen;
static void __cdecl hookLetter(int ch, int x, int y, int d, int e, int f) {
    g_name_seen = g_menu_seen = GetTickCount();
    real_letter(ch, x, y, d, e, f);
}

/* Pausenmenue: wie item(), zusaetzlich mit x-Position */
typedef void (__cdecl *pause_fn)(const char *, int, int, int, int, int);
static pause_fn real_pause;
static int g_pause_new(void);
static volatile DWORD g_pause_seen, g_opt_seen;      /* Pause offen / Optionen in der Pause, von pause.h vergroessert */
#define OPT_K 1.2f
#define OPT_X 200
#define OPT_Y 80
#define OPT_TO 118
static void opt_point(POINT *p, const RECT *r) {      /* Zeiger zurueck in die Koordinaten des Spiels */
    p->x = (LONG)(((p->x * 512.0f / r->right - 256) / OPT_K + OPT_X) * r->right / 512);
    p->y = (LONG)(((p->y * 240.0f / r->bottom - OPT_TO) / OPT_K + OPT_Y) * r->bottom / 240);
}
static void __cdecl hookPause(const char *s, int y, int idx, int sel, int x, int extra) {
    if (y == 166) g_pause_seen = GetTickCount();   /* Beschriftung "Pause", kein Eintrag */
    else remember(y, idx, sel, 0, 0);
    if (g_pause_new()) return;
    real_pause(s, y, idx, sel, x, extra);
}

/* Schieberegler: Balken 144 breit (von 512), Wert 0..1 */
typedef struct { int r[4], y; } Box;
typedef void (__attribute__((thiscall)) *slider_fn)(void *, Box *, int, float, int);
static slider_fn real_slider;
static int pause_slider(int x, int y, int width, float span, float value, int knob);
static struct { int x, y; float value, span; DWORD seen; } g_slider[8];      /* span: Strecke von 0 bis 1 */
static int slider_seen(Box *b, int align, float value, int state, int width, float span, int knob) {
    int x = ((int (__cdecl *)(int, int, int, int, int, int))0x432940)(width, b->r[0], b->r[1], b->r[2], b->r[3], align);
    int i, slot = 0;
    EnterCriticalSection(&g_lock);
    for (i = 0; i < 8; i++) {
        if (g_slider[i].y == b->y) { slot = i; break; }
        if (g_slider[i].seen < g_slider[slot].seen) slot = i;
    }
    if (g_debug && g_slider[slot].value != value) logf_("regler x=%d y=%d wert %d/1000 zustand %d", x, b->y, (int)(value * 1000), state);
    g_slider[slot].x = x; g_slider[slot].y = b->y; g_slider[slot].value = value; g_slider[slot].span = span; g_slider[slot].seen = GetTickCount();
    LeaveCriticalSection(&g_lock);
    return pause_slider(x, b->y, width, span, value, knob);
}
static void __attribute__((thiscall)) hookSlider(void *self, Box *b, int align, float value, int state) {
    if (!slider_seen(b, align, value, state, 0x90, 128, 0)) real_slider(self, b, align, value, state);
}
static slider_fn real_slider2;      /* zweite Bauart: Helligkeit, Kontrast, Gamma */
static void __attribute__((thiscall)) hookSlider2(void *self, Box *b, int align, float value, int state) {
    if (!slider_seen(b, align, value, state, 0x98, 128, 1)) real_slider2(self, b, align, value, state);
}
/* dieselben beiden, schmaler, in den Optionen der Pause */
static slider_fn real_slider3, real_slider4;
static void __attribute__((thiscall)) hookSlider3(void *self, Box *b, int align, float value, int state) {
    if (!slider_seen(b, align, value, state, 0x50, 64, 0)) real_slider3(self, b, align, value, state);
}
static void __attribute__((thiscall)) hookSlider4(void *self, Box *b, int align, float value, int state) {
    if (!slider_seen(b, align, value, state, 0x58, 64, 1)) real_slider4(self, b, align, value, state);
}

static void *detour(DWORD addr, const BYTE *expect, size_t n, void *hook) {
    BYTE *tr, jmp[16];
    DWORD old;
    if (memcmp((void *)addr, expect, n)) return NULL;
    tr = VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memcpy(tr, (void *)addr, n);
    tr[n] = 0xE9; *(LONG *)(tr + n + 1) = (LONG)(addr + n - ((DWORD)tr + n + 5));
    memset(jmp, 0x90, sizeof jmp);
    jmp[0] = 0xE9; *(LONG *)(jmp + 1) = (LONG)((DWORD)hook - (addr + 5));
    VirtualProtect((void *)addr, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy((void *)addr, jmp, n);
    VirtualProtect((void *)addr, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)addr, n);
    return tr;
}

/* Tasten direkt in den Tastaturzustand legen, den das Spiel je Bild ueber DirectInput abfragt.
   Ueber SendInput gingen Tasten verloren, sobald eine echte Maus gleichzeitig Ereignisse lieferte. */
static volatile DWORD g_name_box, g_save_seen;   /* eigene Namenseingabe / eigene Spielstand-Auswahl zuletzt gezeichnet */
static volatile LONG g_ui_click, g_key_auto;
static void type_keys(BYTE *state);
static volatile LONG g_key, g_down, g_up;   /* DIK-Code, noch gedrueckt / losgelassen zu meldende Abfragen */

static void inject_keys(BYTE *state) {
    LONG k = g_key;
    if (!k) return;
    if (g_down > 0) { state[k] = 0x80; g_down--; }
    else if (g_up > 0) { state[k] = 0; g_up--; }
    else if (g_key_auto) { g_key_auto = 0; g_key = 0; }
}

static void press_back(void) { if (!g_key) { g_down = 2; g_up = 2; g_key_auto = 1; g_key = 0x01; } }

static void tap(WORD scan, int extended) {
    DWORD start = GetTickCount();
    g_down = 2; g_up = 2;
    g_key = scan | (extended ? 0x80 : 0);
    while ((g_down > 0 || g_up > 0) && GetTickCount() - start < 500) Sleep(4);
    if (g_debug && (g_down > 0 || g_up > 0)) logf_("maus: taste %x nicht abgeholt", scan);
    g_key = 0;
}

static BOOL CALLBACK findWin(HWND h, LPARAM out) {
    DWORD pid; RECT r;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || !GetClientRect(h, &r) || r.right < 320) return TRUE;
    *(HWND *)out = h;
    return FALSE;
}

static void *swap_slot(void **slot, void *hook) {
    void *old = *slot;
    DWORD prot;
    VirtualProtect(slot, sizeof *slot, PAGE_EXECUTE_READWRITE, &prot);
    *slot = hook;
    VirtualProtect(slot, sizeof *slot, prot, &prot);
    return old;
}

#include "sound.h"

/* dgVoodoo klappt das Vollbild beim Raustabben in die Taskleiste. Verhindern, ausser man will es selbst. */
static volatile DWORD g_may_minimize;
static LRESULT CALLBACK cbtProc(int code, WPARAM w, LPARAM l) {
    if (code == HCBT_MINMAX && (LOWORD(l) == SW_MINIMIZE || LOWORD(l) == SW_SHOWMINIMIZED || LOWORD(l) == SW_SHOWMINNOACTIVE)) {
        int ok = g_may_minimize && (int)(GetTickCount() - g_may_minimize) < 1000;
        if (g_debug) logf_("fokus: minimieren %s", ok ? "erlaubt" : "verhindert");
        if (!ok) return 1;
    }
    return CallNextHookEx(NULL, code, w, l);
}

/* Titelleiste, Verschieben und Knoepfe an Windows weiterreichen, das Spiel verschluckt sie */
static WNDPROC g_gameproc;
static LRESULT CALLBACK frameProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (g_debug && (m == WM_ACTIVATEAPP || m == WM_ACTIVATE || m == WM_KILLFOCUS || m == WM_SETFOCUS || m == WM_SIZE || m == WM_SYSCOMMAND))
        logf_("fokus: nachricht %x %lx", m, (long)w);
    if (m == WM_SYSCOMMAND && (w & 0xFFF0) == SC_MINIMIZE) g_may_minimize = GetTickCount() | 1;
    /* Beim Raustabben weiterlaufen: dem Spiel den Verlust gar nicht erst melden */
    if ((m == WM_ACTIVATEAPP && !w) || (m == WM_ACTIVATE && !LOWORD(w)) || m == WM_KILLFOCUS) return DefWindowProcA(h, m, w, l);
    if (g_debug && (m == WM_NCLBUTTONDOWN || m == WM_SYSCOMMAND || m == WM_ENTERSIZEMOVE || m == WM_EXITSIZEMOVE))
        logf_("fenster: nachricht %x %lx", m, (long)w);
    if (g_debug && (m == WM_WINDOWPOSCHANGING || m == WM_MOVING)) { RECT r; GetWindowRect(h, &r); logf_("fenster: %x bei %ld,%ld flags %x", m, r.left, r.top, m == WM_WINDOWPOSCHANGING ? ((WINDOWPOS *)l)->flags : 0); }
    if (!g_window_mode) return CallWindowProcA(g_gameproc, h, m, w, l);
    if (m == WM_NCHITTEST || m == WM_NCPAINT || m == WM_NCACTIVATE || m == WM_WINDOWPOSCHANGING || m == WM_MOVING || m == WM_NCLBUTTONDOWN || m == WM_NCLBUTTONUP || m == WM_NCMOUSEMOVE ||
        (m == WM_SYSCOMMAND && ((w & 0xFFF0) == SC_MOVE || (w & 0xFFF0) == SC_MINIMIZE || (w & 0xFFF0) == SC_RESTORE)))
        return DefWindowProcA(h, m, w, l);
    return CallWindowProcA(g_gameproc, h, m, w, l);
}

/* dgVoodoo haengt sich spaeter vor frameProc und zeigt nach dem Raustabben keine neuen Bilder mehr:
   Ton und Spiel laufen weiter, das Bild steht. Deshalb ganz vorne einhaengen und ihm den Verlust verschweigen. */
static HWND game_window(void);
static WNDPROC g_outer;
static LRESULT CALLBACK topProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (!IsIconic(h) && !(g_may_minimize && (int)(GetTickCount() - g_may_minimize) < 1000) &&
        ((m == WM_ACTIVATEAPP && !w) || (m == WM_ACTIVATE && !LOWORD(w)) || m == WM_KILLFOCUS)) {
        if (g_debug) logf_("fokus: %x verschwiegen", m);
        return DefWindowProcA(h, m, w, l);
    }
    return CallWindowProcA(g_outer, h, m, w, l);
}
static void stay_on_top_of_chain(void) {
    static HWND h; static int given_up;
    if (!h || !IsWindow(h)) { h = game_window(); if (!h) return; g_outer = NULL; given_up = 0; }
    WNDPROC now = (WNDPROC)GetWindowLongA(h, GWL_WNDPROC);
    if (now == topProc || given_up) return;
    if (g_outer && now != g_outer && now != frameProc) { given_up = 1; logf_("fokus: fremde Fensterprozedur %p", now); return; }
    g_outer = now;
    SetWindowLongA(h, GWL_WNDPROC, (LONG)topProc);
    logf_("fokus: vor %p eingehaengt (eigene %p)", now, frameProc);
}

/* Fenstermodus: das Spielfenster gleich mit Titelleiste und gewaehlter Groesse erzeugen */
static HWND WINAPI hookCreateWindow(DWORD ex, LPCSTR cls, LPCSTR title, DWORD style, int x, int y, int w, int h,
                                    HWND parent, HMENU menu, HINSTANCE inst, LPVOID param) {
    int sw = (int)reg_number("ScreenW"), sh = (int)reg_number("ScreenH");
    if (g_window_mode && !parent && sw > 0 && sh > 0) {
        RECT r = {0, 0, sw, sh}, work;
        style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_VISIBLE;
        ex &= ~WS_EX_TOPMOST;
        AdjustWindowRectEx(&r, style, FALSE, ex);
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
        w = r.right - r.left; h = r.bottom - r.top;
        x = work.left + max(0, (work.right - work.left - w) / 2);
        y = work.top + max(0, (work.bottom - work.top - h) / 2);
        title = "Aladdin - Nasiras Rache";
    }
    HWND wnd = CreateWindowExA(ex, cls, title, style, x, y, w, h, parent, menu, inst, param);
    logf_("fenster %dx%d bei %d,%d -> %p", w, h, x, y, wnd);
    if (wnd && !parent && !g_gameproc) {
        sound_init();
        DisableProcessWindowsGhosting();   /* auch beim Laden nie einfrieren */
        SetWindowsHookExA(WH_CBT, cbtProc, NULL, GetCurrentThreadId());
        g_gameproc = (WNDPROC)SetWindowLongA(wnd, GWL_WNDPROC, (LONG)frameProc);
    }
    return wnd;
}

/* Spiel oder Wrapper ziehen das Fenster spaeter auf Bildschirmgroesse: Groesse halten, Position frei lassen */
static void keepSize(HWND h) {
    static HWND done;
    int sw = (int)reg_number("ScreenW"), sh = (int)reg_number("ScreenH");
    RECT c, r, work, now;
    if (sw <= 0 || sh <= 0 || IsIconic(h) || !GetClientRect(h, &c) || (c.right == sw && c.bottom == sh && h == done)) return;
    SetRect(&r, 0, 0, sw, sh);
    AdjustWindowRectEx(&r, GetWindowLongA(h, GWL_STYLE), FALSE, GetWindowLongA(h, GWL_EXSTYLE));
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    GetWindowRect(h, &now);
    int w = r.right - r.left, ht = r.bottom - r.top;
    int x = work.left + max(0, (work.right - work.left - w) / 2), y = work.top + max(0, (work.bottom - work.top - ht) / 2);
    SetWindowPos(h, HWND_NOTOPMOST, x, y, w, ht, SWP_ASYNCWINDOWPOS | SWP_NOACTIVATE);
    done = h;
}

static BOOL WINAPI hookPlacement(HWND h, const WINDOWPLACEMENT *wp) { return TRUE; }

/* Seit dem letzten Aufruf gedrueckt? Bit 0 faengt auch sehr kurze Klicks */
static int pressed(int vk, int *was) {
    SHORT s = GetAsyncKeyState(vk);
    int down = (s & 0x8000) != 0, hit = (down && !*was) || (!down && !*was && (s & 1));
    *was = down;
    return hit;
}

/* vorzeichenbehaftet: ein Eintrag kann eine Millisekunde juenger sein als "now" */
#define RECENT(t) ((t) && (int)(now - (t)) < 150)

/* Regler zum Zeiger ziehen, solange die Taste gehalten wird */
static int drag_slider(HWND h, int y) {
    int i, x, steps = 0, first = 1;
    float value, span, before = -1;
    for (;;) {
        DWORD now = GetTickCount();
        POINT p; RECT rc;
        GetCursorPos(&p); ScreenToClient(h, &p); GetClientRect(h, &rc);
        EnterCriticalSection(&g_lock);
        for (i = 0; i < 8; i++) if (RECENT(g_slider[i].seen) && g_slider[i].y == y) break;
        if (i < 8) { x = g_slider[i].x; value = g_slider[i].value; span = g_slider[i].span; }
        LeaveCriticalSection(&g_lock);
        if (i == 8 || !rc.right) return !first;
        if (RECENT(g_opt_seen)) opt_point(&p, &rc);
        int px = p.x * 512 / rc.right;
        if (first && (px < x - 6 || px > x + span + 16 + 6)) return 0;
        first = 0;
        float want = (px - x - 8) / span;
        want = want < 0 ? 0 : want > 1 ? 1 : want;
        float diff = want - value;
        int held = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        if (GetForegroundWindow() != h) return 1;
        if (fabsf(diff) > 4.4f / span) {      /* gut ein halber Schritt (8 Punkte) */
            if (value == before && ++steps > 3) return 1;   /* bewegt sich nicht mehr */
            if (value != before) steps = 0;
            before = value;
            tap(diff > 0 ? 0x4D : 0x4B, 1);
        } else if (!held) return 1;
        else { steps = 0; before = -1; Sleep(8); }
    }
}

static DWORD WINAPI mouseThread(LPVOID unused) {
    POINT last = {0, 0};
    DWORD clicked = 0;
    DWORD goal = 0;      /* angesteuerter Eintrag einer Liste, die unter dem Zeiger weiterrutschen kann */
    int goal_dir = 0;
    int click = 0, hover = 0, tries = 0, wasLeft = 0, wasRight = 0, seen = 0;
    test_volume();
    for (;;) {
        HWND h = NULL;
        POINT p, c;
        RECT rc;
        DWORD now;
        int left, right, my, mx, i, best = -1, bestd = 14, sel = 0, idx = 0, sely, y = 0, side = 0, x0 = 0;
        Sleep(8);
        test_peak();
        EnumWindows(findWin, (LPARAM)&h);
        if (!h) { if (seen) g_grab = 0; continue; }
        seen = 1;
        if (g_window_mode) keepSize(h);
        {
            static int focused;
            int fg = GetForegroundWindow() == h, held = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            if (focused && !fg) g_grab = 0;
            focused = fg;
            if (fg && !g_grab && held) {
                POINT q; RECT qr;
                GetCursorPos(&q); ScreenToClient(h, &q); GetClientRect(h, &qr);
                if (PtInRect(&qr, q)) g_grab = 2;
            }
            if (g_grab == 2 && !held) g_grab = 1;
        }
        left = pressed(VK_LBUTTON, &wasLeft);
        right = pressed(VK_RBUTTON, &wasRight);
        if (GetForegroundWindow() != h || playing()) { click = hover = 0; continue; }
        now = GetTickCount();
        if (RECENT(g_save_seen)) {      /* die neue Spielstand-Auswahl wertet Klicks selbst aus */
            if (left) g_ui_click = 1;
            if (right) press_back();
            click = hover = 0;
            continue;
        }
        GetCursorPos(&p);
        if (p.x != last.x || p.y != last.y) { hover = 1; tries = 0; last = p; goal = 0; }
        if (left || !(click || hover)) goal = 0;
        c = p;
        ScreenToClient(h, &c);
        GetClientRect(h, &rc);
        if (c.x < 0 || c.y < 0 || c.x >= rc.right || c.y >= rc.bottom || !rc.bottom) { click = 0; continue; }
        if (RECENT(g_opt_seen)) opt_point(&c, &rc);
        my = c.y * 240 / rc.bottom;
        mx = c.x * 320 / rc.right;

        EnterCriticalSection(&g_lock);
        for (i = 0; i < 24; i++) {
            int d = abs(my - (g_items[i].y - 6));
            if ((g_items[i].side == 1 || g_items[i].side == 2) && (mx < 160) != (g_items[i].side == 1)) continue;
            if (RECENT(g_items[i].seen) && d < bestd) { bestd = d; best = i; }
        }
        sely = -1;
        if (best >= 0) {
            side = g_items[best].side; x0 = g_items[best].x;
            sel = g_items[best].sel; idx = g_items[best].idx; y = sely = g_items[best].y;
            for (i = 0; i < 24; i++)
                if (RECENT(g_items[i].seen) && g_items[i].idx == sel && g_items[i].sel == sel) sely = g_items[i].y;
        }
        if (best >= 0 && g_items[best].side == 3) {
            int top = 1000, cur = -1;
            for (i = 0; i < 24; i++)
                if (g_items[i].side == 3 && RECENT(g_items[i].seen) && g_items[i].y < top) top = g_items[i].y;
            for (i = 0; i < 24; i++)
                if (g_items[i].side == 3 && RECENT(g_items[i].seen) && g_items[i].sel && g_items[i].y != top) cur = g_items[i].y;
            if (cur < 0 || (y == top && !goal)) best = -1;
            else {
                if (!goal) { goal = g_items[best].id; goal_dir = y < cur ? -1 : 1; }
                else if (g_items[best].id != goal) {
                    int at = -1;
                    for (i = 0; i < 24; i++) if (g_items[i].side == 3 && g_items[i].id == goal && now - g_items[i].seen < 60 && (at < 0 || g_items[i].seen > g_items[at].seen)) at = i;
                    if (at >= 0) { best = at; y = g_items[at].y; x0 = g_items[at].x; }
                    else y = cur + goal_dir;      /* gerade nicht im Bild: weiter in dieselbe Richtung */
                }
                idx = y; sel = sely = cur;
            }
        }
        /* Spielstand-Kaestchen sind keine Texteintraege: erkennen, ob nur die Ueberschrift da ist */
        int head = 0, other = 0, both = 0;
        for (i = 0; i < 24; i++) {
            if (!RECENT(g_items[i].seen)) continue;
            if (g_items[i].side && g_items[i].side != 3 && g_items[i].y == 118) { head = 1; both |= g_items[i].side; }
            else if (!g_items[i].side && g_items[i].y <= 40) head = 1;
            else other = 1;
        }
        LeaveCriticalSection(&g_lock);

        if (left && RECENT(g_name_seen)) { tap(0x1C, 0); click = 0; continue; }
        if (left && best < 0 && head && !other && my >= 150 && my <= 200) {
            int slot = mx >= 28 && mx < 100 ? 0 : mx >= 124 && mx < 196 ? 1 : mx >= 220 && mx < 292 ? 2 : -1;
            if (slot >= 0) {
                if (both == 3) { tap(0x1C, 0); Sleep(900); }  /* erst "Neues Spiel"/"Laden" bestaetigen */
                tap(0x4B, 1); tap(0x4B, 1);                   /* links bleibt am ersten Platz stehen */
                for (i = 0; i < slot; i++) tap(0x4D, 1);
                Sleep(250);
                tap(0x1C, 0);
                if (g_debug) logf_("maus: spielstand %d", slot + 1);
                click = hover = 0;
                continue;
            }
        }

        if (g_debug && left) logf_("maus: taste %lu eintrag %d idx %d sel %d y %d", now % 100000, best, idx, sel, my);
        if (left) { click = 1; clicked = now; tries = 0; }
        if (right && RECENT(g_menu_seen)) { tap(0x01, 0); click = 0; }

        if (best < 0) { if ((int)(now - clicked) > (goal ? 2500 : 250)) click = 0; continue; }
        if (sel == idx) {
            hover = tries = 0;
            if (click && side == 3 && drag_slider(h, y)) { click = 0; continue; }
            if (click) {
                /* Optionen: neben dem Text (Pfeile, Regler) links/rechts verstellen, auf dem Text bestaetigen */
                int key = 0x1C, x = c.x * 512 / rc.right, mid = RECENT(g_opt_seen) ? OPT_X : RECENT(g_pause_seen) ? 208 : 256;
                if (side == 3) key = x < x0 - 6 ? 0x4B : x > 2 * mid - x0 + 6 ? 0x4D : 0x1C;
                if (g_debug) logf_("maus: %s", key == 0x1C ? "enter" : key == 0x4B ? "links" : "rechts");
                tap(key, key != 0x1C);
                click = 0;
            }
        } else if (click || hover) {
            /* bis zum Eintrag unter dem Zeiger laufen; gesperrte Eintraege nach einigen Versuchen aufgeben */
            if (++tries > (goal ? 30 : 12)) { click = hover = 0; continue; }
            if (g_debug) logf_("maus: zu idx %d (sel %d) y %d sely %d seite %d", idx, sel, y, sely, g_items[best].side);
            tap(sely == y ? (idx > sel ? 0x4D : 0x4B) : (idx > sel ? 0x50 : 0x48), 1);
        }
    }
    return 0;
}

/* Mauszeiger im Spielfenster sichtbar lassen und nicht vom Spiel festsetzen */
static int WINAPI hookShowCursor(BOOL show) { return show ? ShowCursor(TRUE) : 0; }
static HCURSOR WINAPI hookSetCursor(HCURSOR c) { return SetCursor(c ? c : LoadCursorA(NULL, (LPCSTR)IDC_ARROW)); }
static BOOL WINAPI hookSetCursorPos(int x, int y) { return TRUE; }

/* Das Spiel belegt die Maus ueber DirectInput exklusiv: dann steht der Windows-Zeiger still
   und eine echte Maus kann nirgends hinzeigen. Deshalb immer "nicht exklusiv" anfordern. */
typedef HRESULT (WINAPI *dicreate_fn)(HINSTANCE, DWORD, void **, void *);
typedef HRESULT (WINAPI *createdev_fn)(void *, const GUID *, void **, void *);
typedef HRESULT (WINAPI *coop_fn)(void *, HWND, DWORD);
static createdev_fn real_createdev;
static void **g_coop_vt[4];
static coop_fn g_coop_real[4];
typedef HRESULT (WINAPI *state_fn)(void *, DWORD, void *);
static state_fn g_state_real[4];


static HRESULT WINAPI hookCoop(void *dev, HWND wnd, DWORD flags) {
    void **vt = *(void ***)dev;
    DWORD use = (flags & ~(1 | 0x10)) | 2;  /* EXCLUSIVE und NOWINKEY weg, NONEXCLUSIVE an */
    int i;
    for (i = 0; i < 4; i++)
        if (g_coop_vt[i] == vt) {
            logf_("dinput: zugriff %lx -> %lx", flags, use);
            return g_coop_real[i](dev, wnd, use);
        }
    return E_FAIL;
}

/* Filme laufen in einer Schleife, die Windows nie antwortet. Nach 5 Sekunden ohne Fokus friert
   Windows das Bild ein ("Keine Rueckmeldung"). Deshalb hier die Nachrichten abholen. */
static void video_messages(void) {
    MSG m;
    while (PeekMessageA(&m, NULL, 0, 0, PM_NOREMOVE)) {
        if (m.message == WM_QUIT) return;
        PeekMessageA(&m, NULL, 0, 0, PM_REMOVE);
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
}

static HRESULT WINAPI hookState(void *dev, DWORD cb, void *data) {
    if (cb == 256) stay_on_top_of_chain();
    if (g_in_video && cb == 256) video_messages();
    void **vt = *(void ***)dev;
    int i;
    for (i = 0; i < 4; i++)
        if (g_coop_vt[i] == vt) {
            HRESULT hr = g_state_real[i](dev, cb, data);
            if (FAILED(hr) && cb == 256) {   /* nach dem Raustabben: neu anmelden, sonst keine Taste gedrueckt */
                ((HRESULT (WINAPI *)(void *))vt[7])(dev);
                hr = g_state_real[i](dev, cb, data);
                if (FAILED(hr)) { memset(data, 0, cb); return S_OK; }
            }
            if (SUCCEEDED(hr) && cb == 256) { type_keys(data); play_keys(data); inject_keys(data); }   /* 256 Bytes: nur die Tastatur */
            return hr;
        }
    return E_FAIL;
}

static void patch_coop(void *dev) {
    void **vt = *(void ***)dev;
    int i;
    for (i = 0; i < 4; i++) {
        if (g_coop_vt[i] == vt) return;
        if (!g_coop_vt[i]) {
            g_coop_vt[i] = vt;
            g_coop_real[i] = (coop_fn)vt[13];
            g_state_real[i] = (state_fn)vt[9];
            swap_slot(&vt[13], (void *)hookCoop);
            swap_slot(&vt[9], (void *)hookState);
            return;
        }
    }
}

static HRESULT WINAPI hookCreateDevice(void *di, const GUID *guid, void **dev, void *outer) {
    static const GUID device2 = {0x5944E682, 0xC92E, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0, 0}};
    HRESULT hr = real_createdev(di, guid, dev, outer);
    if (SUCCEEDED(hr) && dev && *dev) {
        IUnknown *u = (IUnknown *)*dev, *u2 = NULL;
        patch_coop(*dev);
        if (SUCCEEDED(u->lpVtbl->QueryInterface(u, &device2, (void **)&u2)) && u2) {
            patch_coop(u2);
            u2->lpVtbl->Release(u2);
        }
    }
    return hr;
}

static HRESULT WINAPI hookDirectInputCreate(HINSTANCE inst, DWORD version, void **di, void *outer) {
    static dicreate_fn real;
    if (!real) real = (dicreate_fn)GetProcAddress(LoadLibraryA("dinput.dll"), "DirectInputCreateA");
    HRESULT hr = real(inst, version, di, outer);
    if (SUCCEEDED(hr) && di && *di && !real_createdev) {
        void **vt = *(void ***)*di;
        real_createdev = (createdev_fn)vt[3];
        swap_slot(&vt[3], (void *)hookCreateDevice);
    }
    return hr;
}

static void mouse_init(void) {
    static const BYTE itemOld[8] = {0x8B, 0x44, 0x24, 0x0C, 0x8B, 0x4C, 0x24, 0x10};
    static const BYTE textOld[7] = {0x83, 0xEC, 0x20, 0x8B, 0x44, 0x24, 0x28};
    char mode[8] = {0};
    DWORD cb = sizeof mode - 1;
    g_window_mode = !RegGetValueA(HKEY_CURRENT_USER, "Software\\AladdinRemaster\\Launcher", "Mode",
                                  RRF_RT_REG_SZ, NULL, mode, &cb) && mode[0] == '1';
    /* Testschalter als Datei neben der Aladdin.exe, damit auch ein Start ueber den Explorer pruefbar ist */
    if (GetFileAttributesA("AladdinFix.debug") != INVALID_FILE_ATTRIBUTES) {
        SetEnvironmentVariableA("ALADDINFIX_DEBUG", "1");
        SetEnvironmentVariableA("ALADDINFIX_VOLUME", "20");
    }
    g_debug = GetEnvironmentVariableA("ALADDINFIX_DEBUG", NULL, 0) != 0;
    InitializeCriticalSection(&g_lock);
    static const BYTE videoOld[7] = {0x8B, 0x44, 0x24, 0x04, 0x50, 0x6A, 0x00};
    static const BYTE strOld[7] = {0x83, 0xEC, 0x1C, 0x8D, 0x44, 0x24, 0x38};
    static const BYTE sliderOld[7] = {0x83, 0xEC, 0x14, 0x8B, 0x44, 0x24, 0x1C};
    real_slider = (slider_fn)detour(0x4342a0, sliderOld, sizeof sliderOld, (void *)hookSlider);
    static const BYTE slider2Old[7] = {0x83, 0xEC, 0x10, 0x8B, 0x44, 0x24, 0x18};
    real_slider2 = (slider_fn)detour(0x434420, slider2Old, sizeof slider2Old, (void *)hookSlider2);
    static const BYTE slider3Old[7] = {0x8B, 0x44, 0x24, 0x08, 0x53, 0x55, 0x56};
    real_slider3 = (slider_fn)detour(0x434850, slider3Old, sizeof slider3Old, (void *)hookSlider3);
    real_slider4 = (slider_fn)detour(0x434930, slider3Old, sizeof slider3Old, (void *)hookSlider4);
    real_str = (str_fn)detour(0x448f70, strOld, sizeof strOld, (void *)hookStr);
    static const BYTE letterOld[5] = {0x0F, 0xBE, 0x4C, 0x24, 0x04};
    real_letter = (letter_fn)detour(0x44a490, letterOld, sizeof letterOld, (void *)hookLetter);
    real_pause = (pause_fn)detour(0x44a400, itemOld, sizeof itemOld, (void *)hookPause);
    real_pair = (pair_fn)detour(0x44a2e0, itemOld, sizeof itemOld, (void *)hookPair);
    real_video = (video_fn)detour(0x420f30, videoOld, sizeof videoOld, (void *)hookVideo);
    real_item = (item_fn)detour(0x44a1a0, itemOld, sizeof itemOld, (void *)hookItem);
    real_text = (text_fn)detour(0x449d30, textOld, sizeof textOld, (void *)hookText);
    if (!real_item) { logf_("maus: unbekannte Aladdin.exe"); return; }
    patch("USER32.dll", "CreateWindowExA", (void *)hookCreateWindow);
    if (g_window_mode) patch("USER32.dll", "SetWindowPlacement", (void *)hookPlacement);
    patch("DINPUT.dll", "DirectInputCreateA", (void *)hookDirectInputCreate);
    patch("USER32.dll", "ShowCursor", (void *)hookShowCursor);
    patch("USER32.dll", "SetCursor", (void *)hookSetCursor);
    patch("USER32.dll", "SetCursorPos", (void *)hookSetCursorPos);
    CreateThread(NULL, 0, mouseThread, NULL, 0, NULL);
}
