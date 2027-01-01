/* Spielstand-Auswahl (Startmenue und im Spiel), Levelauswahl und Namenseingabe.
   Der Ablauf bleibt beim Spiel: wir lassen seine Funktion rechnen, verwerfen ihre Bilder und zeichnen
   den Zustand selbst. Mausklicks setzen die Auswahl direkt und druecken dann Enter. */

#define SLOT(i) ((BYTE *)0x4b260c + 0x900 * (i))         /* 0 belegt, 1-3 Kuerzel, 6 Leben, 8 Welt, 9 Level, 0xb Zusatz, 0x11 Fortschritt */
#define DISK(i) ((BYTE *)0x608d30 + 0x900 * (i))
#define CHARSET ((const char *)0x4a1ca4)
#define NAMELEN 12
static const char *str_at(int a) { return (const char *)I32(a + 4 * I32(0x4b2604)); }
static const WCHAR *loc(const WCHAR *de, const WCHAR *en) { return !strncmp(str_at(0x4a8d5c), "Neues", 5) ? de : en; }

/* ---- Namen: das Spiel kennt nur drei Zeichen, der volle Name steht daneben in slots.nam ---- */
typedef struct { char three[4]; DWORD id; WCHAR name[NAMELEN + 4]; } LongName;
static LongName g_names[3];
static int g_names_read;
static WCHAR g_typed[NAMELEN + 1];
static int g_typed_for = -1;             /* eingegebener Name wartet aufs Speichern in diesem Platz */
static void names_load(void) {
    FILE *f;
    if (g_names_read) return;
    g_names_read = 1;
    if ((f = fopen("slots.nam", "rb"))) { if (fread(g_names, sizeof g_names, 1, f) != 1) memset(g_names, 0, sizeof g_names); fclose(f); }
    int i; for (i = 0; i < 3; i++) g_names[i].name[NAMELEN] = 0;
}
static int code_of(WCHAR c) {            /* Zeichen im Vorrat des Spiels */
    WCHAR d[8]; const char *p;
    if (c == 0xDF) c = 'S';
    if (c > 127 && FoldStringW(MAP_COMPOSITE, &c, 1, d, 8) > 0) c = d[0];
    if (c < 128 && c > 32 && (p = memchr(CHARSET, toupper(c), 39))) return (int)(p - CHARSET);
    return c == ' ' ? 39 : 37;           /* Leerzeichen, sonst '-' */
}
static void slot_name(int i, WCHAR *o) {
    BYTE *s = SLOT(i); int k;
    names_load();
    if (!memcmp(g_names[i].three, s + 1, 3) && g_names[i].name[0] && g_names[i].id == *(DWORD *)(DISK(i) + 0xAC)) { wcscpy(o, g_names[i].name); return; }
    for (k = 0; k < 3; k++) o[k] = s[1 + k] < 40 ? CHARSET[s[1 + k]] : ' ';
    for (o[k] = 0; k && o[k - 1] == ' '; ) o[--k] = 0;
}
typedef int (__cdecl *write_fn)(BYTE *, int);
static write_fn real_write;
static int __cdecl hookWrite(BYTE *slot, int i) {
    int r, k;
    /* Das Original speichert nur auf den naechsten freien Platz: uebersprungene Plaetze leer anlegen */
    for (k = I32(0x608d28); k >= 0 && i < 3 && k < i; k++) { memset((void *)(0x608d30 + 0x900 * k), 0, 0x900); I32(0x608d28) = k + 1; }
    r = real_write(slot, i);
    if ((r & 255) && i >= 0 && i < 3 && g_typed_for == i) {
        FILE *f;
        names_load();
        memset(&g_names[i], 0, sizeof g_names[i]);
        memcpy(g_names[i].three, slot + 1, 3); g_names[i].id = *(DWORD *)(slot + 0xAC); wcscpy(g_names[i].name, g_typed[0] ? g_typed : L"Aladdin");
        if ((f = fopen("slots.nam", "wb"))) { fwrite(g_names, sizeof g_names, 1, f); fclose(f); }
        g_typed_for = -1;
        logf_("spielstand %d benannt", i + 1);
    }
    return r;
}

/* ---- Eingabe ---- */
static void type_push(WCHAR c) {
    int n = (int)wcslen(g_typed);
    if (c == 8) { if (n) g_typed[n - 1] = 0; }
    else if (n < NAMELEN && c >= 32 && (n || c != 32)) { g_typed[n] = c; g_typed[n + 1] = 0; }
}
/* Tastaturzustand des Spiels: waehrend der Namenseingabe gehoeren alle Tasten ausser Enter und Esc dem Namen */
static void type_keys(BYTE *st) {
    static BYTE was[256]; static DWORD back; int k;
    if (!g_name_box || GetTickCount() - g_name_box > 250) { memcpy(was, st, 256); return; }
    for (k = 1; k < 256; k++) {
        int down = st[k] & 0x80, hit = down && !(was[k] & 0x80);
        was[k] = st[k];
        if (k == 0x1C || k == 0x9C || k == 0x01) continue;
        st[k] = 0;
        if (k == 0x0E && down) {
            if (hit) { back = GetTickCount() + 380; type_push(8); }
            else if ((int)(GetTickCount() - back) > 0) { back = GetTickCount() + 45; type_push(8); }
            continue;
        }
        if (!hit) continue;
        if (k >= 0x47 && k <= 0x52) { static const char pad[] = "789-456+1230"; type_push(pad[k - 0x47]); continue; }
        if (k > 0x56 && k != 0xB5) continue;
        BYTE ks[256] = {0}; WCHAR out[4]; HKL kl = GetKeyboardLayout(0);
        UINT vk = MapVirtualKeyExW(k, MAPVK_VSC_TO_VK, kl);
        if (GetAsyncKeyState(VK_SHIFT) & 0x8000) ks[VK_SHIFT] = 0x80;
        if (GetKeyState(VK_CAPITAL) & 1) ks[VK_CAPITAL] = 1;
        if (vk && ToUnicodeEx(vk, k, ks, out, 4, 4, kl) == 1 && out[0] >= 32) type_push(out[0]);
    }
}

typedef struct { float x0, y0, x1, y1; int id; } Zone;
static Zone g_zone[64];
static int g_nzone, g_hot, g_hit, g_moved;     /* unter dem Zeiger, angeklickt, Maus bewegt */
enum { Z_NEW = 1, Z_LOAD, Z_YES, Z_NO, Z_OK, Z_BACK, Z_SLOT = 10, Z_NODE = 20 };
static void zone(float x, float y, float w, float h, int id) { if (g_nzone < 64) g_zone[g_nzone++] = (Zone){x, y, x + w, y + h, id}; }

static void press(int scan) { if (!g_key) { g_down = 2; g_up = 2; g_key_auto = 1; g_key = scan; } }

static void read_mouse(void) {
    static POINT last; POINT p; RECT r; HWND hw = game_window(); int i, was = g_hot;
    float x, y;
    g_hot = g_hit = g_moved = 0;
    if (hw && GetForegroundWindow() == hw && GetCursorPos(&p) && ScreenToClient(hw, &p) && GetClientRect(hw, &r) && PtInRect(&r, p)) {
        x = (float)p.x * UI_W / r.right; y = (float)p.y * UI_H / r.bottom;
        g_moved = p.x != last.x || p.y != last.y; last = p;
        for (i = 0; i < g_nzone && !g_hot; i++) if (x >= g_zone[i].x0 && x < g_zone[i].x1 && y >= g_zone[i].y0 && y < g_zone[i].y1) g_hot = g_zone[i].id;
        if (g_ui_click) { g_hit = g_hot; if (g_debug) logf_("maus: feld %d", g_hit); }
    }
    if (g_hot != was) g_moved = 1;
    g_ui_click = 0;
    g_nzone = 0;
    g_save_seen = g_menu_seen = GetTickCount() | 1;
    show_cursor();
}
/* Klick oder Zeigen auf Ja/Nein */
static void ask_mouse(int var) {
    if (g_hot == Z_YES && (g_moved || g_hit)) I32(var) = 1;
    if (g_hot == Z_NO && (g_moved || g_hit)) I32(var) = 0;
    if (g_hit == Z_YES || g_hit == Z_NO) press(0x1C);
}

/* ---- Bilder ---- */
static struct { Img card, lit, dlg, field, btn, btnlit, node, nodelit, pic[28], coin, gem, blue; int W, H, ok; void *dd; } S;
static float su, sox;             /* Einheit (Hundertstel der Bildhoehe) und linker Rand der 178 Einheiten breiten Flaeche */

static int bake_panel(Img *im, float w, float h, float r, DWORD top, DWORD bottom, float alpha, int lit) {
    float m = 1.6f * su, e = (lit ? 0.42f : 0.20f) * su;
    int W = (int)(w * su + 2 * m), H = (int)(h * su + 2 * m), x, y, ok;
    DWORD *px = calloc(W * H, 4);
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        float X = x + 0.5f, Y = y + 0.5f, R = r * su, d = box_d(X, Y, m, m, W - m, H - m, R);
        float nx = X < m + R ? X - m - R : X > W - m - R ? X - W + m + R : 0, ny = Y < m + R ? Y - m - R : Y > H - m - R ? Y - H + m + R : 0, n = sqrtf(nx * nx + ny * ny);
        if (n < 1e-3f) { ny = Y < H / 2.0f ? -1 : 1; n = 1; }
        DWORD *p = px + y * W + x;
        over(p, rgb(0x080210, 0.5f), 1 - smooth(-0.5f * su, 1.5f * su, d));
        if (d < 1) {
            over(p, mixc(rgb(top, alpha), rgb(bottom, alpha), clampf((Y - m) / (H - 2 * m), 0, 1)), in(d));
            over(p, rgb(0xFFFFFF, 0.10f), in(d + 0.3f * su) * (1 - smooth(m, m + 0.10f * (H - 2 * m), Y)));
        }
        gold_edge(p, d + e, e, nx / n, ny / n);
    }
    ok = img_make(im, px, W, H);
    free(px);
    return ok;
}
static void panel_draw(Img *im, float x, float y, float alpha) { if (im->mat && alpha > 0.004f) img_draw(im, x - 1.6f * su, y - 1.6f * su, im->w, im->h, shade(alpha)); }

/* Levelbilder: der wellige Rand faellt weg, die Ecken werden rund */
static int bake_pic(Img *im, int no, int round) {
    int w, h, x, y, ix = round ? 5 : 0, iy = round ? 5 : 0, ok;
    DWORD *p = sprite_px(no, &w, &h), *cut, *hd;
    if (!p) return 0;
    if (w <= 2 * ix + 8 || h <= 2 * iy + 8) { free(p); return 0; }
    int cw = w - 2 * ix, ch = h - 2 * iy;
    cut = malloc(cw * ch * 4);
    for (y = 0; y < ch; y++) for (x = 0; x < cw; x++) cut[y * cw + x] = p[(y + iy) * w + x + ix] | (round ? 0xFF000000 : 0);
    hd = round ? make_hd(cut, cw, ch, 0) : make_toon(cut, cw, ch);
    cw *= HD; ch *= HD;
    if (round) for (y = 0; y < ch; y++) for (x = 0; x < cw; x++) {
        float sx = 36.0f / cw, sy = 33.0f / ch, d = box_d((x + 0.5f) * sx, (y + 0.5f) * sy, 0, 0, 36, 33, 1.8f) / sy;
        hd[y * cw + x] = (hd[y * cw + x] & 0xFFFFFF) | (DWORD)(in(d + 0.5f) * 255) << 24;
    }
    ok = img_make(im, hd, cw, ch);
    free(p); free(cut); free(hd);
    return ok;
}

static int save_ready(void) {
    static int tried; int i;
    if (S.W != UI_W || S.H != UI_H || S.dd != (void *)I32(0x4af684)) {
        DWORD t = GetTickCount();
        S.W = UI_W; S.H = UI_H; S.dd = (void *)I32(0x4af684); tried = 0;
        for (i = 0; i < 28; i++) img_free(&S.pic[i]);
        img_free(&S.coin);
        su = min(UI_H / 100.0f, UI_W / 178.0f); sox = (UI_W - 178 * su) / 2;
        S.ok = gdip() && (g_dot.mat || bake_dot()) && (g_bg.mat || bake_bg())
            && bake_panel(&S.card, 40, 53, 2.6f, 0x2C2348, 0x120C26, 0.90f, 0) && bake_panel(&S.lit, 40, 53, 2.6f, 0x5A3A58, 0x2A1636, 0.94f, 1)
            && bake_panel(&S.dlg, 92, 40, 3.0f, 0x35294F, 0x140D28, 0.97f, 1) && bake_panel(&S.field, 68, 10, 1.6f, 0x0A0614, 0x171028, 0.95f, 0)
            && bake_panel(&S.btn, 28, 8.4f, 4.0f, 0x3A2E54, 0x1C1433, 0.95f, 0) && bake_panel(&S.btnlit, 28, 8.4f, 4.0f, 0xB4691A, 0x6A300C, 0.98f, 1);
        logf_("spielstaende: %d in %lu ms", S.ok, GetTickCount() - t);
    }
    /* Die Levelbilder sind nur im Startmenue geladen; einmal hochgerechnet bleiben sie auch im Spiel nutzbar */
    if (S.ok && I32(0x4b1e28) == 0xb && tried < 28) for (i = 0; i < 3 && tried < 28; i++, tried++) bake_pic(&S.pic[tried], *(signed char *)(0x4a1661 + 12 * ((BYTE *)0x4b20d8)[4 * tried + 2]), 1);
    if (S.ok && I32(0x4b1e28) == 0xb && !S.coin.mat) { bake_pic(&S.coin, 0, 0); bake_pic(&S.gem, 1, 0); bake_pic(&S.blue, 0x5e, 0); }
    return S.ok;
}

static const BYTE *node(int i) { return (BYTE *)0x4b20d8 + 4 * i; }      /* Welt, Level, Bild, Endkampf */
static int find_node(int world, int level, int boss) {
    int i, near_ = -1;
    for (i = 0; i < 28; i++) {
        const BYTE *n = node(i);
        if (n[0] != world) continue;
        if (near_ < 0) near_ = i;
        if (boss ? n[3] == 1 : n[1] == level && n[3] != 1) return i;
    }
    return near_;
}
/* Bezeichnung wie im Spiel: Welt + Level, Kampf mit ..., Verlies ... */
static void place_name(int world, int level, int boss, WCHAR *a, WCHAR *b) {
    int l = 4 * I32(0x4b2604), num = level;
    const char *s;
    b[0] = 0; a[0] = 0;
    if (world < 1 || world > 8) return;
    if (boss) s = *(char **)(I32(0x4a8fc8 + 4 * world) + l);
    else if (world == 2 && level == 4) s = str_at(0x4a8dd8);
    else if (world == 2 && level > 1) { s = str_at(0x4a8dd4); num--; }
    else { s = *(char **)(I32(0x4a8fa4 + 4 * world) + l); if (world == 6) num = 1; }
    widen(s, a);
    if (!boss && !(world == 2 && level == 4)) { widen(str_at(0x4a8ddc), b); wsprintfW(b + wcslen(b), L" %d", num); }
}

/* ---- Zeichnen (Vorderstes zuerst) ---- */
static float fit(const WCHAR *s, float x, float y, float size, float room, int style, int align, float alpha) {
    float w = 0;
    text(s, size * su, style, &w);
    if (w > room * su) { float k = room * su / w; y += size * (1 - k) * 0.55f; size *= k; }
    return draw_text(s, sox + x * su, y * su, size * su, style, align, alpha);
}
static void button(float x, float y, const WCHAR *s, int id, int lit, float alpha) {
    fit(s, x + 14, y + 1.15f, 4.6f, 24, lit ? T_GOLD : T_CREAM, 1, alpha);
    panel_draw(lit ? &S.btnlit : &S.btn, sox + x * su, y * su, alpha);
    zone(sox + x * su, y * su, 28 * su, 8.4f * su, id);
}
static void backdrop(void) {
    draw_dust(100 + (GetTickCount() & 0xFFFFFF) / 1000.0f);
    img_draw(&g_bg, -0.02f * UI_W, -0.02f * UI_H, g_bg.w, g_bg.h, 0xFF75667E);
    g_back_tick = GetTickCount();
}
static void hint(const WCHAR *s) { draw_text(s, UI_W / 2.0f, 92.5f * su, 3.0f * su, T_DIM, 1, 0.95f); }

static void draw_slots(int sel, int live, float alpha) {
    static float glow[3]; int i;
    for (i = 0; i < 3; i++) {
        float x = 21 + 48.0f * i, y = 29.5f, X = sox + x * su, Y; WCHAR n[24], a[64], b[64]; BYTE *s = SLOT(i);
        glow[i] += ((live && i == sel) - glow[i]) * 0.30f;
        y -= glow[i] * 1.0f; Y = y * su;
        if (s[0]) {
            int boss = s[0xb] == 1, k = find_node(s[8], s[9], boss);
            slot_name(i, n); place_name(s[8], s[9], boss, a, b);
            fit(n, x + 20, y + 35.6f, 5.6f, 36, live && i == sel ? T_GOLD : T_CREAM, 1, alpha);
            fit(a, x + 20, y + 42.6f, 3.3f, 36, T_DIM, 1, alpha);
            fit(b, x + 20, y + 46.8f, 3.3f, 36, T_DIM, 1, alpha);
            if (k >= 0 && S.pic[k].mat) img_draw(&S.pic[k], X + 2 * su, Y + 2 * su, 36 * su, 33 * su, 0xFF000000 | (int)(255 * alpha) * 0x010101);
        } else {
            draw_text(L"+", X + 20 * su, Y + 5.0f * su, 20 * su, T_DIM, 1, 0.75f * alpha);
            fit(loc(L"Freier Platz", L"Empty slot"), x + 20, y + 37.5f, 4.2f, 36, live && i == sel ? T_GOLD : T_DIM, 1, alpha);
        }
        panel_draw(&S.lit, X, Y, glow[i] * alpha); panel_draw(&S.card, X, Y, alpha);
        if (glow[i] > 0.02f) quad(&g_dot.mat[0], X - 16 * su, Y - 16 * su, X + 56 * su, Y + 69 * su, 0, 0, 64.0f / g_dot.tw, 64.0f / g_dot.th, gold(0.40f * glow[i] * alpha), GLOW);
        if (live) zone(X, Y, 40 * su, 53 * su, Z_SLOT + i);
    }
}

/* Frage mit Ja und Nein; der Text darf umbrechen */
static void question(const char *q1, const char *q2, int yes) {
    WCHAR a[96] = L"", b[96] = L"", c[64], d[64]; float w;
    widen(q1, a); if (q2) widen(q2, b);
    text(a, 5.0f * su, T_CREAM, &w);
    if (!b[0] && w > 82 * su) {      /* am Leerzeichen naechst der Mitte teilen */
        int n = (int)wcslen(a), i, at = 0;
        for (i = 1; i < n; i++) if (a[i] == ' ' && abs(i - n / 2) < abs(at - n / 2)) at = i;
        if (at) { wcscpy(b, a + at + 1); a[at] = 0; }
    }
    widen(str_at(0x4a8d94), c); widen(str_at(0x4a8d98), d);
    fit(a, 89, b[0] ? 35.5f : 39, 5.0f, 84, T_CREAM, 1, 1);
    if (b[0]) fit(b, 89, 42.5f, 5.0f, 84, T_CREAM, 1, 1);
    button(56, 54.5f, c, Z_YES, yes, 1); button(94, 54.5f, d, Z_NO, !yes, 1);
    panel_draw(&S.dlg, sox + 43 * su, 29 * su, 1);
}
static void message(const char *s) {
    WCHAR a[96]; widen(s, a);
    fit(a, 89, 45, 5.4f, 84, T_CREAM, 1, 1);
    panel_draw(&S.dlg, sox + 43 * su, 29 * su, 1);
}
static void name_box(void) {
    float w = 0, x, size = 6.4f * su; int n = (int)wcslen(g_typed);
    fit(loc(L"Name des Spielstands", L"Name of the save"), 89, 32.2f, 4.6f, 84, T_GOLD, 1, 1);
    if (n) { text(g_typed, size, T_CREAM, &w); if (w > 62 * su) { size *= 62 * su / w; w = 62 * su; } }
    x = UI_W / 2.0f - w / 2;
    if (n) draw_text(g_typed, x, 46 * su - size * 0.68f, size, T_CREAM, 0, 1);
    else fit(loc(L"Namen eintippen", L"Type a name"), 89, 43.2f, 4.0f, 60, T_DIM, 1, 0.8f);
    if (GetTickCount() / 480 % 2 == 0 && n < NAMELEN && n) {
        quad(&g_dot.mat[0], x + w + 0.7f * su, 42.4f * su, x + w + 1.2f * su, 49.0f * su, 31.0f / g_dot.tw, 31.0f / g_dot.th, 32.0f / g_dot.tw, 32.0f / g_dot.th, 0xFFFFD070, GLOW);
    }
    panel_draw(&S.field, sox + 55 * su, 41 * su, 1);
    button(56, 56, L"OK", Z_OK, g_hot != Z_BACK, 1);
    button(94, 56, loc(L"Zur\x00FC" L"ck", L"Back"), Z_BACK, g_hot == Z_BACK, 1);
    panel_draw(&S.dlg, sox + 43 * su, 29 * su, 1);
}

static void draw_levels(void) {
    static float pos = -1, glow[28]; static DWORD seen;
    int cur = I32(0x4b2174), i, slot = *(BYTE *)0x4b25ec; BYTE *s = SLOT(slot < 3 ? slot : 0);
    WCHAR a[64], b[64]; float x;
    if (cur < 0 || cur > 27) return;
    if (pos < 0 || GetTickCount() - seen > 1000) pos = (float)cur;
    seen = GetTickCount();
    pos += (cur - pos) * 0.22f;
    const BYTE *n = node(cur);
    int idx = n[3] == 1 ? 5 * n[0] - 1 : 5 * n[0] - 6 + n[1], open = idx <= s[0x11];
    place_name(n[0], n[1], n[3] == 1, a, b);
    if (open) { fit(a, 89, 74, 5.8f, 120, T_GOLD, 1, 1); fit(b, 89, 81.5f, 4.0f, 80, T_CREAM, 1, 1); }
    else fit(loc(L"Noch nicht erreicht", L"Not reached yet"), 89, 76, 5.0f, 120, T_DIM, 1, 1);
    if (open && n[3] != 1 && S.coin.mat) {      /* gesammelte Muenzen und Edelsteine dieses Levels */
        BYTE coins = s[0x14 + idx], gems = s[0x3a + idx];
        wsprintfW(b, L"%d", coins); draw_text(b, sox + 142 * su, 79.2f * su, 4.6f * su, T_CREAM, 0, 1);
        img_draw(&S.coin, sox + 134.5f * su, 78.7f * su, 6.3f * su, 6.7f * su, 0xFFFFFFFF);
        wsprintfW(b, L"%d", gems & 3); draw_text(b, sox + 157 * su, 79.2f * su, 4.6f * su, T_CREAM, 0, 1);
        img_draw(&S.gem, sox + 150.0f * su, 78.9f * su, 5.2f * su, 6.2f * su, 0xFFFFFFFF);
        if (gems & 0x80 && S.blue.mat) img_draw(&S.blue, sox + 163.0f * su, 78.9f * su, 5.2f * su, 6.2f * su, 0xFFFFFFFF);
    }
    for (i = 0; i < 28; i++) {      /* gewaehltes Level gross in der Mitte, die anderen daneben */
        float d = i - pos, k = clampf(1 - fabsf(d), 0, 1), z = 0.62f + 0.38f * k, w = 40 * z, h = 37 * z;
        x = 89 + d * 30 + (d > 0 ? min(d, 1.0f) : max(d, -1.0f)) * 6 - w / 2;
        n = node(i); idx = n[3] == 1 ? 5 * n[0] - 1 : 5 * n[0] - 6 + n[1]; open = idx <= s[0x11];
        glow[i] += ((i == cur) - glow[i]) * 0.3f;
        if (sox + (x + w) * su < -10 || sox + x * su > UI_W + 10) continue;
        float X = sox + x * su, Y = (50 - h / 2) * su; int g = (int)(mixf(150, 255, glow[i]));
        if (open && S.pic[i].mat) img_draw(&S.pic[i], X + 1.5f * z * su, Y + 1.5f * z * su, (w - 3 * z) * su, (h - 3 * z) * su, 0xFF000000 | g * 0x010101);
        else draw_text(L"?", X + w / 2 * su, Y + h * 0.5f * su - 15 * z * su, 22 * z * su, T_DIM, 1, 0.8f);
        float m = 1.6f * su * z;
        if (glow[i] > 0.004f) img_draw(&S.nodelit, X - m, Y - m, w * su + 2 * m, h * su + 2 * m, shade(glow[i]));
        img_draw(&S.node, X - m, Y - m, w * su + 2 * m, h * su + 2 * m, shade(1));
        if (glow[i] > 0.02f) quad(&g_dot.mat[0], X - 14 * su, Y - 14 * su, X + (w + 14) * su, Y + (h + 14) * su, 0, 0, 64.0f / g_dot.tw, 64.0f / g_dot.th, gold(0.40f * glow[i]), GLOW);
        zone(X, Y, w * su, h * su, Z_NODE + i);
    }
}
static int node_ready(void) { return S.node.mat || (bake_panel(&S.node, 40, 37, 2.6f, 0x2C2348, 0x120C26, 0.92f, 0) && bake_panel(&S.nodelit, 40, 37, 2.6f, 0x5A3A58, 0x2A1636, 0.94f, 1)); }

/* ---- Namenseingabe des Spiels ersetzen ---- */
typedef void (__cdecl *name_fn)(int);
static name_fn real_name;
static void __cdecl hookName(int slot) {
    int i, n;
    if (!S.ok || slot < 0 || slot > 2) { real_name(slot); return; }
    if (GetTickCount() - g_name_box > 400) {      /* Eingabe beginnt: vorhandenen Namen anbieten */
        g_typed[0] = 0;
        if (I32(0x4b1e28) != 0xb && SLOT(slot)[0]) slot_name(slot, g_typed);
    }
    g_name_box = GetTickCount() | 1;
    g_typed_for = slot;
    const WCHAR *s = g_typed[0] ? g_typed : L"Aladdin";      /* nichts getippt: Name des Helden */
    n = (int)wcslen(s);
    for (i = 0; i < 3; i++) SLOT(slot)[1 + i] = ((BYTE *)0x4b20bc)[i] = i < n ? code_of(s[i]) : 39;
}

/* ---- Levelauswahl: das Original schiebt seine Karte bei jedem Schritt ueber eine Sekunde weit; sofort springen ---- */
static void go_node(int i) {
    i = max(0, min(27, i));
    I32(0x4b2174) = i; I32(0x4b2178) = 0;
    I32(0x4b2188) = max(0, *(WORD *)(0x4a166a + 12 * node(i)[2]) - 0xc8);
}
/* Tasten selbst abfragen: das Original verschluckt schnelle Anschlaege. d: Gamepad ueber die Karte des Originals */
static void step_nodes(void) {
    static DWORD next, seen; static int was;
    int go = I32(0x4b2178), d = 0;
    if (GetForegroundWindow() == game_window())
        d = GetAsyncKeyState(VK_RIGHT) & 0x8000 || GetAsyncKeyState('D') & 0x8000 ? 1 : GetAsyncKeyState(VK_LEFT) & 0x8000 || GetAsyncKeyState('A') & 0x8000 ? -1 : 0;
    DWORD now = GetTickCount();
    if (d || was) seen = now;
    if (go) go_node(I32(0x4b2174) + (RECENT(seen) ? 0 : go == 1 ? 1 : -1));
    if (d && (d != was || (int)(GetTickCount() - next) > 0)) { go_node(I32(0x4b2174) + d); next = GetTickCount() + (d != was ? 420 : 130); }
    was = d;
}

/* ---- Startmenue ---- */
typedef int (__cdecl *two_fn)(int, int);
static two_fn real_tsave;
static void settle(void) { memset((void *)0x4b2157, 0xFF, 3); }      /* die Kaestchen des Originals fallen erst herein */
static int __cdecl hookTSave(int a, int b) {
    Poly *old = UI_LIST; int st = I32(0x4b2094), r, i;
    if (!save_ready() || !node_ready()) return real_tsave(a, b);
    read_mouse();
    if (st == 3 || st == 5) g_typed_for = -1;      /* Eingabe abgebrochen */
    if (st == 3) {
        settle();
        if (g_moved && (g_hot == Z_NEW || g_hot == Z_LOAD) && (SLOT(0)[0] || SLOT(1)[0] || SLOT(2)[0])) I32(0x4b2164) = g_hot == Z_LOAD;
        if (g_hit == Z_NEW || g_hit == Z_LOAD) press(0x1C);
    }
    if (st == 5 && (g_hit == Z_NEW || g_hit == Z_LOAD)) I32(0x4b2164) = g_hit == Z_LOAD;
    if (st == 5 && g_hot >= Z_SLOT && g_hot < Z_SLOT + 3 && (g_moved || g_hit)) I32(0x4b20a8) = g_hot - Z_SLOT;
    if ((st == 3 || st == 5) && g_hit >= Z_SLOT && g_hit < Z_SLOT + 3) {
        i = g_hit - Z_SLOT;
        if (st == 3) {      /* direkt aufs Kaestchen: belegt laedt, leer beginnt neu */
            I32(0x4b2164) = SLOT(i)[0] != 0; I32(0x4b2094) = 5; I32(0x4a160c) = -1; I32(0x4b20d0) = 0x28;
            I32(0x4b20a8) = i;
        }
        press(0x1C);
    }
    if (st == 4) ask_mouse(0x4b45cc);
    if (st == 1) ask_mouse(0x4b45d8);
    if (st == 0xf && g_hit == Z_OK) press(0x1C);
    if (g_hit == Z_BACK) press(0x01);
    if (st == 0x10 && g_hit >= Z_NODE && g_hit < Z_NODE + 28) {
        i = g_hit - Z_NODE;
        if (i == I32(0x4b2174)) press(0x1C); else go_node(i);
    }
    r = real_tsave(a, b);
    if (st == 0x10) step_nodes();
    UI_LIST = old;
    st = I32(0x4b2094);
    WCHAR s1[64], s2[64];
    int mode = I32(0x4b2164), pick = I32(0x4b20a8), modal = st == 4 || st == 1 || st == 0xf || st == 0x12 || st == 0x15;
    if (st == 4) question(str_at(0x4a8e00), NULL, I32(0x4b45cc));
    if (st == 1) question(str_at(0x4a8fa0), str_at(0x4a8fa4), I32(0x4b45d8));
    if (st == 0x12) message(str_at(0x4a8e08));
    if (st == 0x15) message(str_at(0x4a8e0c));
    if (st == 0xf) { name_box(); hint(loc(L"Einfach lostippen  \x00B7  Enter speichert  \x00B7  Esc geht zur\x00FC" L"ck", L"Just type  \x00B7  Enter saves  \x00B7  Esc goes back")); }
    if (st == 0x10) {
        fit(loc(L"Level w\x00E4hlen", L"Choose a level"), 89, 9, 8.0f, 150, T_GOLD, 1, 1);
        hint(loc(L"Klick auf das gro\x00DF" L"e Bild oder Enter startet  \x00B7  Esc geht zur\x00FC" L"ck", L"Click the large picture or press Enter to start  \x00B7  Esc goes back"));
        draw_levels();
    } else if (st != 0x17 && st != 0x14 && st != 0xd) {
        float dim = modal ? 0.35f : 1;
        widen(str_at(0x4a8d5c), s1); widen(str_at(0x4a8d60), s2);
        if (!modal) {
            hint(st == 3 ? loc(L"Neues Spiel oder Spielstand anklicken  \x00B7  Esc geht zur\x00FC" L"ck", L"Click New Game or a save  \x00B7  Esc goes back")
                         : mode ? loc(L"Welchen Spielstand laden?", L"Which save do you want to load?") : loc(L"Auf welchem Platz speichern?", L"Which slot should be used?"));
            button(59, 15.5f, s1, Z_NEW, !mode, 1); button(91, 15.5f, s2, Z_LOAD, mode, 1);
        }
        fit(loc(L"Spielst\x00E4nde", L"Saved games"), 89, 4.0f, 7.0f, 150, T_GOLD, 1, dim);
        draw_slots(pick, st == 5 || (st == 3 && g_hot >= Z_SLOT), dim);
        if (st == 3) for (i = 0; i < 3; i++) zone(sox + (21 + 48.0f * i) * su, 29.5f * su, 40 * su, 53 * su, Z_SLOT + i);
    }
    backdrop();
    return r;
}

/* ---- Speichern im Spiel ---- */
typedef int (__cdecl *none_fn)(void);
static none_fn real_gsave;
static int __cdecl hookGSave(void) {
    Poly *old = UI_LIST; int st = I32(0x4b45ac), sub = I32(0x4b45b4), r;
    if (!save_ready()) return real_gsave();
    read_mouse();
    if (st == 1) {
        g_typed_for = -1;
        if (sub == 7) ask_mouse(0x4b45c4);
        else if (I32(0x4b2584)) {
            settle();
            if (g_hot >= Z_SLOT && g_hot < Z_SLOT + 3 && (g_moved || g_hit)) I32(0x4b45bc) = g_hot - Z_SLOT;
            if (g_hit >= Z_SLOT && g_hit < Z_SLOT + 3) press(0x1C);
        } else ask_mouse(0x4b45d8);
    }
    if (st == 2) ask_mouse(0x4b45cc);
    if (st == 3 && g_hit == Z_OK) press(0x1C);
    if (g_hit == Z_BACK) press(0x01);
    r = real_gsave();
    UI_LIST = old;
    st = I32(0x4b45ac); sub = I32(0x4b45b4);
    int modal = 1;
    if (st == 1 && sub == 7) question(strncmp(str_at(0x4a8d5c), "Neues", 5) ? str_at(0x4a8e24) : "Auf demselben Platz speichern?", NULL, I32(0x4b45c4));
    else if (st == 1 && !I32(0x4b2584)) question(str_at(0x4a8fa0), str_at(0x4a8e04), I32(0x4b45d8));
    else if (st == 2) question(str_at(0x4a8e00), NULL, I32(0x4b45cc));
    else if (st == 3) { name_box(); hint(loc(L"Einfach lostippen  \x00B7  Enter speichert  \x00B7  Esc geht zur\x00FC" L"ck", L"Just type  \x00B7  Enter saves  \x00B7  Esc goes back")); }
    else if (st == 0xe) message(str_at(0x4a8e0c));
    else modal = 0;
    if (!modal) hint(loc(L"Auf welchem Platz speichern?  \x00B7  Esc geht zur\x00FC" L"ck", L"Which slot should be used?  \x00B7  Esc goes back"));
    fit(loc(L"Spiel speichern", L"Save game"), 89, 9.5f, 8.0f, 150, T_GOLD, 1, modal ? 0.35f : 1);
    draw_slots(I32(0x4b45bc), !modal, modal ? 0.35f : 1);
    backdrop();
    return r;
}

/* Levelende: "Moechtest du speichern?" */
typedef void (__cdecl *ask_fn)(void);
static ask_fn real_ask;
static void __cdecl hookAsk(void) {
    Poly *old = UI_LIST; int st = I32(0x52bdac);
    if (!save_ready()) { real_ask(); return; }
    read_mouse();
    ask_mouse(0x4b45c4);
    real_ask();
    UI_LIST = old;
    if (st == 2) question(str_at(0x4a8df8), NULL, I32(0x4b45c4));
    else question(str_at(0x4a8da4), (const char *)0x4a245c, I32(0x4b45c4));
}

static void save_init(void) {
    static const BYTE aOld[5] = {0xA1, 0xAC, 0xBD, 0x52, 0x00};
    static const BYTE tOld[5] = {0xA1, 0x94, 0x20, 0x4B, 0x00}, gOld[5] = {0xA1, 0x9C, 0x1C, 0x4A, 0x00}, nOld[5] = {0xA1, 0x28, 0x1E, 0x4B, 0x00};
    static const BYTE wOld[6] = {0x8B, 0x44, 0x24, 0x08, 0x85, 0xC0};
    real_write = (write_fn)detour(0x44efd0, wOld, sizeof wOld, (void *)hookWrite);
    if (real_write) real_name = (name_fn)detour(0x41f810, nOld, sizeof nOld, (void *)hookName);
    if (real_name) real_tsave = (two_fn)detour(0x41bf70, tOld, sizeof tOld, (void *)hookTSave);
    if (real_tsave) real_gsave = (none_fn)detour(0x41fd70, gOld, sizeof gOld, (void *)hookGSave);
    if (real_gsave) real_ask = (ask_fn)detour(0x429630, aOld, sizeof aOld, (void *)hookAsk);
    if (!real_ask) logf_("spielstaende: unbekannte Aladdin.exe");
}
