/* Moderne Steuerung im Spiel: Kamera frei mit der Maus, WASD, Leertaste, Umschalt.
   Alles gilt nur, waehrend man Aladdin selbst steuert. Menues, Vorfuehrung und
   Zwischensequenzen bleiben unveraendert.
   Einheiten des Spiels: Orte 4096 = 1 Kachel, Winkel 4096 = eine Umdrehung. */
#include <math.h>
#define I32(a) (*(volatile int *)(a))
#define TURN 4096.0f
#define RAD(a) ((a) * 6.2831853f / TURN)

typedef void (__cdecl *cam_fn)(void);
typedef void (__cdecl *view_fn)(int *, int *, int);
typedef int (__cdecl *ray_fn)(int *, int *, int, int, int, int *, int *);
static cam_fn real_cam;
static view_fn real_view;

static volatile DWORD g_play_tick;   /* zuletzt selbst gespielt */
static int g_free;                   /* Kamera gehoert der Maus */
static int g_hidden;                 /* Zeiger versteckt */
static float g_yaw, g_pitch, g_dist = 3900, g_room = 3900, g_height;
static int g_look_x, g_look_y;
static int g_set[3];                 /* zuletzt gesetzter Abstand Kamera - Aladdin */

static int playing(void) { return g_play_tick && GetTickCount() - g_play_tick < 120; }

static void show_cursor(void) { if (g_hidden) { g_hidden = 0; ShowCursor(TRUE); } }

/* Freie Strecke vom Drehpunkt zur Kamera, damit sie nicht in Waenden steckt */
static float free_way(const int *from, const float *dir, float want) {
    int world = I32(0x4b0208), a[4] = {from[0], from[1], from[2], 0}, b[4] = {0}, n1[4], n2[4], i;
    float lo = 0, hi = want + 300;
    if (!world) return want;
    for (i = 0; i < 9; i++) {
        float t = i ? (lo + hi) / 2 : hi;
        b[0] = a[0] + (int)(dir[0] * t); b[1] = a[1] + (int)(dir[1] * t); b[2] = a[2] + (int)(dir[2] * t);
        if (((ray_fn)0x41cad0)(a, b, world, 0x80, 0x80, n1, n2) & 3) hi = t;
        else if (!i) return want;
        else lo = t;
    }
    return lo > 700 ? lo - 300 : 400;
}

static void place(int *eye, int *target, int settle) {
    int pl = I32(0x622694), p[3], i;
    float dir[3], room, cp = cosf(RAD(g_pitch));
    dir[0] = -sinf(RAD(g_yaw)) * cp; dir[1] = sinf(RAD(g_pitch)); dir[2] = -cosf(RAD(g_yaw)) * cp;
    p[0] = I32(pl + 0x30); p[2] = I32(pl + 0x38);
    float y = (float)I32(pl + 0x34) + 1000;
    if (settle) g_height += (fabsf(y - g_height) > 4096 ? 1.0f : 0.4f) * (y - g_height);   /* Spruenge weicher */
    p[1] = (int)g_height;
    room = free_way(p, dir, g_dist);
    if (room < g_room) g_room = room;
    else if (settle) g_room += (room - g_room) * 0.15f;
    for (i = 0; i < 3; i++) { eye[i] = p[i] + (int)(dir[i] * g_room); target[i] = p[i]; }
}

static HWND game_window(void) {
    static HWND h;
    if (!IsWindow(h)) { h = NULL; EnumWindows(findWin, (LPARAM)&h); }
    return h;
}

/* Mausweg seit dem letzten Bild; der Zeiger bleibt dabei in der Fenstermitte */
static int mouse_delta(int fresh, int *dx, int *dy) {
    static POINT mid;
    HWND h = game_window();
    RECT r; POINT p, c;
    *dx = *dy = 0;
    if (!h || !g_grab || GetForegroundWindow() != h || !GetClientRect(h, &r) || r.right < 100) { show_cursor(); mid.x = -1; return 0; }
    c.x = r.right / 2; c.y = r.bottom / 2;
    ClientToScreen(h, &c);
    GetCursorPos(&p);
    if (!fresh && c.x == mid.x && c.y == mid.y) { *dx = p.x - c.x; *dy = p.y - c.y; }
    mid = c;
    if (p.x != c.x || p.y != c.y) SetCursorPos(c.x, c.y);
    if (!g_hidden) { g_hidden = 1; ShowCursor(FALSE); }
    return 1;
}

#include "far.h"
static volatile int g_speed;          /* Aladdins Tempo je Bild */

static void __cdecl hookCam(void) {
    static int n, quiet, pull;
    far_restore();
    int cam = I32(0x6226a0), pl = I32(0x622694), dx, dy, i, off[3], jump = 0, dist, aim, fresh;
    if (I32(0x4b1e28) != 4 || !cam || !pl || I32(0x4ac6ec)) { g_free = 0; real_cam(); return; }
    fresh = !playing();
    g_play_tick = GetTickCount();
    mouse_delta(fresh, &dx, &dy);
    static int last[2];
    g_speed = abs(I32(pl + 0x30) - last[0]) + abs(I32(pl + 0x38) - last[1]);
    last[0] = I32(pl + 0x30); last[1] = I32(pl + 0x38);

    for (i = 0; i < 3; i++) off[i] = I32(cam + 0x30 + 4 * i) - I32(pl + 0x30 + 4 * i);
    dist = (int)sqrtf((float)off[0] * off[0] + (float)off[1] * off[1] + (float)off[2] * off[2]);
    aim = abs(I32(0x622628) - I32(pl + 0x30)) + abs(I32(0x622630) - I32(pl + 0x38));
    for (i = 0; i < 3; i++) jump += abs(off[i] - g_set[i]);
    /* Will das Spiel selbst die Kamera fuehren (Szene, Ego-Sicht, Kameraschnitt)? */
    int own = (I32(cam + 0xec) & 0x800000) || aim > 3500 || dist < 900 || dist > 14000;
    if (g_debug && (*(unsigned short *)I32(0x52af3c) & 0xA8F0) && !(n % 1))
        logf_("U tempo %d sp %d %d %d anim %d tasten %x", g_speed, I32(pl + 0x30), I32(pl + 0x34), I32(pl + 0x38), I32(pl + 0x108) & 0xFFFF, *(unsigned short *)I32(0x52af3c));
    if (g_debug && (!(n++ % 15) || (g_free && jump > 1500)))
        logf_("K frei %d eigen %d sprung %d abstand %d aim %d gier %d (spiel %d) neig %d raum %d maus %d,%d sp %d %d %d rot %d flags %x %x",
            g_free, own, jump, dist, aim, (int)g_yaw, I32(cam + 0x24) >> 12, (int)g_pitch, (int)g_room, dx, dy,
            I32(pl + 0x30), I32(pl + 0x34), I32(pl + 0x38), I32(pl + 0x24) >> 12, I32(cam + 0xec), I32(pl + 0xec));
    /* zieht das Spiel die Kamera mehrere Bilder lang weit weg, etwa in die Ego-Sicht: nachgeben */
    pull = g_free && jump > 1500 ? pull + 1 : 0;
    g_look_x = g_look_y = 0;
    int ego = *(unsigned short *)I32(0x52af3c) & 0x400;            /* Ego-Sicht, solange F gehalten wird */
    if (ego) { g_look_x = dx; g_look_y = dy; quiet = 12; }         /* dort schaut die Maus sich um */
    if (g_free && (ego || own || jump > 5000 || pull > 4)) { g_free = 0; if (!ego) quiet = 30; }
    else if (quiet) quiet--;
    if (!g_free && !own && !quiet && abs(dx) + abs(dy) > 2) {
        g_free = 1;
        g_yaw = atan2f(-(float)off[0], -(float)off[2]) * TURN / 6.2831853f;
        g_pitch = atan2f((float)off[1] - 1000, sqrtf((float)off[0] * off[0] + (float)off[2] * off[2])) * TURN / 6.2831853f;
        g_dist = dist < 3400 ? 3400 : dist > 4200 ? 4200 : dist;
        g_room = g_dist;
        g_height = (float)I32(pl + 0x34) + 1000;
    }
    if (g_free) {
        int eye[3], target[3];
        g_yaw -= dx * 1.6f;   /* groesserer Winkel = nach links */
        g_pitch += dy * 1.3f;
        while (g_yaw > TURN / 2) g_yaw -= TURN;
        while (g_yaw < -TURN / 2) g_yaw += TURN;
        if (g_pitch > 800) g_pitch = 800;
        if (g_pitch < -200) g_pitch = -200;
        place(eye, target, 0);
        for (i = 0; i < 3; i++) {
            I32(cam + 0x30 + 4 * i) = eye[i];
            I32(0x622628 + 4 * i) = target[i];
            g_set[i] = eye[i] - I32(pl + 0x30 + 4 * i);
        }
        /* Blickrichtung gleich mitsetzen: danach richtet sich, wohin "vorwaerts" laeuft */
        I32(cam + 0x20) = ((int)g_pitch & 0xFFF) << 12;
        I32(cam + 0x24) = ((int)g_yaw & 0xFFF) << 12;
    }
    real_cam();
}

/* Kurz vor dem Zeichnen: Aladdin hat sich inzwischen bewegt, Kamera sauber nachfuehren */
static int g_photo;                   /* Fehlersuche: feste Kamera aus foto.txt (Auge und Ziel relativ zu Aladdin) */
static void __cdecl hookView(int *eye, int *target, int roll) {
    if (g_debug && I32(0x622694) && playing()) {
        FILE *f = fopen("foto.txt", "r");
        int v[6], i, pl = I32(0x622694);
        g_photo = f && fscanf(f, "%d %d %d %d %d %d", v, v + 1, v + 2, v + 3, v + 4, v + 5) == 6;
        if (f) fclose(f);
        if (g_photo) {
            for (i = 0; i < 3; i++) { eye[4 + i] = I32(pl + 0x30 + 4 * i) + v[i]; target[4 + i] = I32(pl + 0x30 + 4 * i) + v[3 + i]; }
            real_view(eye, target, roll);
            return;
        }
    }
    if (g_free && playing() && !I32(0x4ac6ec) && I32(0x622694)) place(eye + 4, target + 4, 1);
    real_view(eye, target, roll);
}

/* Tasten umlegen. Ziel sind immer die im Spiel eingestellten Tasten (Tabelle ab 0x4b1ec8). */
enum { P_LEFT, P_RIGHT, P_UP, P_DOWN, P_L1, P_R1, P_SQUARE, P_CROSS, P_TRIANGLE, P_START, P_L2, P_R2, P_CIRCLE, P_SELECT };
static void play_keys(BYTE *s) {
    static const struct { BYTE key, pad; } map[] = {
        {0x11, P_UP}, {0x1E, P_LEFT}, {0x1F, P_DOWN}, {0x20, P_RIGHT},   /* W A S D */
        {0x39, P_CROSS},                        /* Leertaste: springen */
        {0x2A, P_R1}, {0x36, P_R1},             /* Umschalt: ducken, im Lauf rutschen */
        {0x12, P_TRIANGLE}, {0x21, P_L1},       /* E: Aktion, F: Ego-Perspektive */
        {0x22, P_CIRCLE},                       /* G halten: schleichen, siehe unten */
    };
    enum { N = sizeof map / sizeof *map };
    BYTE down[N];
    int i;
    if (!playing()) return;
    for (i = 0; i < N; i++) { down[i] = s[map[i].key] & 0x80; s[map[i].key] = 0; }
    int focus = GetForegroundWindow() == game_window() && g_grab == 1;
    /* Rechtsklick blockt nur mit gezogenem Saebel. Im Lauf waere dieselbe Taste Rutschen,
       deshalb erst stehen bleiben. */
    int block = focus && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) && I32(0x622844);
    int moving = 0;
    for (i = P_LEFT; i <= P_DOWN; i++) {
        BYTE *k = &s[I32(0x4b1ec8 + 4 * i) & 0xFF];
        if (block) *k = 0;
        moving |= *k & 0x80;
    }
    if (block) memset(down, 0, 4);
    moving |= down[0] | down[1] | down[2] | down[3];
    /* Dieselbe Spieltaste (Kreis) ist im Lauf Rutschen und danach Schleichen. Umschalt loest nur
       das Rutschen aus und laesst sie los, sobald der Schwung weg ist. */
    static int slide, shift_was;
    int shift = (down[5] | down[6]) != 0, sneak = down[9] && !I32(0x622844);   /* mit Saebel hiesse Kreis Blocken */
    down[9] = 0;
    if (shift && !shift_was && moving && g_speed > 200) slide = 1;
    shift_was = shift;
    if (slide && (!shift || slide > 24 || (slide > 4 && g_speed < 110))) slide = 0;
    if (slide) { slide++; down[5] = down[6] = 0; s[I32(0x4b1ec8 + 4 * P_CIRCLE) & 0xFF] = 0x80; }
    /* G: erst abbremsen, sonst wuerde er rutschen */
    static int sneaking;
    if (!sneak || !moving) sneaking = 0;
    else if (sneaking || g_speed < 100) { sneaking = 1; s[I32(0x4b1ec8 + 4 * P_CIRCLE) & 0xFF] = 0x80; }
    else {
        memset(down, 0, 4);
        for (i = P_LEFT; i <= P_DOWN; i++) s[I32(0x4b1ec8 + 4 * i) & 0xFF] = 0;
    }
    if (block && g_speed < 60) s[I32(0x4b1ec8 + 4 * P_CIRCLE) & 0xFF] = 0x80;
    for (i = 0; i < N; i++) if (down[i]) s[I32(0x4b1ec8 + 4 * map[i].pad) & 0xFF] = 0x80;
    if (abs(g_look_x) > 1) s[I32(0x4b1ec8 + 4 * (g_look_x < 0 ? P_LEFT : P_RIGHT)) & 0xFF] = 0x80;
    if (abs(g_look_y) > 1) s[I32(0x4b1ec8 + 4 * (g_look_y < 0 ? P_DOWN : P_UP)) & 0xFF] = 0x80;
    if (focus && (GetAsyncKeyState(VK_LBUTTON) & 0x8000)) s[I32(0x4b1ec8 + 4 * P_SQUARE) & 0xFF] = 0x80;   /* Schwert */
}

/* Fuenfmal Umschalt oeffnet sonst mitten im Spiel den Windows-Dialog "Einrastfunktion".
   Nur fuer die Laufzeit abschalten, nichts dauerhaft speichern. */
static STICKYKEYS g_sticky = {sizeof g_sticky, 0};
static void sticky(int off) {
    static int changed;
    STICKYKEYS k = g_sticky;
    if (off && SystemParametersInfoA(SPI_GETSTICKYKEYS, sizeof g_sticky, &g_sticky, 0)) {
        k = g_sticky;
        if ((k.dwFlags & SKF_STICKYKEYSON) || !(k.dwFlags & SKF_HOTKEYACTIVE)) return;
        k.dwFlags &= ~(SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY);
        changed = SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof k, &k, 0);
    } else if (!off && changed) {
        changed = 0;
        SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof k, &k, 0);
    }
}

static void third_init(void) {
    static const BYTE camOld[5] = {0xA1, 0xA0, 0x26, 0x62, 0x00};
    static const BYTE viewOld[7] = {0x83, 0xEC, 0x10, 0x8B, 0x4C, 0x24, 0x18};
    real_view = (view_fn)detour(0x418f00, viewOld, sizeof viewOld, (void *)hookView);
    if (real_view) real_cam = (cam_fn)detour(0x475eb0, camOld, sizeof camOld, (void *)hookCam);
    if (real_cam) { sticky(1); far_init(); }
    if (!real_cam) logf_("kamera: unbekannte Aladdin.exe");
}
