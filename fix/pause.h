/* Pausenmenue. Der Ablauf bleibt beim Spiel (0x429180 Auswahl, 0x42a8b0 Rahmen und Einfahren), seine Bilder
   werden verworfen. Die Spielszene bleibt im Vollbild stehen und wird beim Oeffnen einmal weichgezeichnet. */

static struct {
    Img glass, pill, cap, white, blur, icon[5];
    int ok, W, H; void *dd;
    float menu, opt, ask, hy, px, py, on[3], row[4], pos[4];      /* row: gewaehlter Eintrag der Optionen, pos gleitet hinterher */
    DWORD seen, start;
} P;
static int g_want_scene;

#define PAUSED I32(0x4b0200)
#define PHASE I32(0x52bde8)             /* 1 oeffnet, 2 offen, 0 schliesst */
#define SEL (*(signed char *)0x52bda6)  /* 1 Optionen, 2 Weiter, 3 Beenden */
#define SUB (*(signed char *)0x52bda7)  /* 0 Menue, 1 Optionen, 4 Beenden-Frage */
#define PAD I32(0x52aed0)
enum { Z_PAUSE = 60 };
#define OPT_SLIDE -5      /* Mitte des Reglers, von seiner y-Angabe aus */
static const int pause_sel[3] = {2, 1, 3};      /* Reihenfolge auf dem Schirm: Weiter, Optionen, Beenden */

static DWORD tint(float a, DWORD c) {
    float k = PREMUL ? a : 1; a = clampf(a, 0, 1); k = clampf(k, 0, 1);
    return (DWORD)(a * 255) << 24 | (DWORD)((c >> 16 & 255) * k) << 16 | (DWORD)((c >> 8 & 255) * k) << 8 | (DWORD)((c & 255) * k);
}

/* ---- Spielszene als weichgezeichneter Hintergrund ---- */
static void blur_line(float *v, int n, int step, int r, float *tmp) {
    int i; float s = 0;
    for (i = -r; i <= r; i++) s += v[max(0, min(n - 1, i)) * step];
    for (i = 0; i < n; i++) { tmp[i] = s / (2 * r + 1); s += v[min(n - 1, i + r + 1) * step] - v[max(0, i - r) * step]; }
    for (i = 0; i < n; i++) v[i * step] = tmp[i];
}
static void scene_grab(void) {
    void *dev = (void *)I32(0x4af68c), *surf = (void *)I32(0x4af69c);
    DDSURFACEDESC2 d; DWORD t = GetTickCount(), m[3], *px; int x, y, c, i, j, w, h, W, H, bits; HRESULT hr;
    typedef HRESULT (WINAPI *scene_fn)(void *);
    if (*(BYTE *)0x4afd99 || !dev || !surf) return;
    COM(dev, 10, scene_fn)(dev);                   /* EndScene: waehrend der Szene darf niemand ans Bild */
    memset(&d, 0, sizeof d); d.dwSize = sizeof d;
    hr = COM(surf, 25, lock_fn)(surf, NULL, &d, DDLOCK_WAIT | DDLOCK_READONLY, NULL);
    if (hr) { COM(dev, 9, scene_fn)(dev); logf_("pause: bild nicht lesbar %lx", hr); return; }
    W = d.dwWidth; H = d.dwHeight; bits = d.ddpfPixelFormat.dwRGBBitCount;
    m[0] = d.ddpfPixelFormat.dwRBitMask; m[1] = d.ddpfPixelFormat.dwGBitMask; m[2] = d.ddpfPixelFormat.dwBBitMask;
    w = min(W / 4, 640); h = min(H / 4, 400);
    float *f = malloc(w * h * 3 * sizeof(float)), *tmp = malloc((w + h) * sizeof(float)); BYTE *row = malloc(W * 4 + 16);
    px = malloc(w * h * 4);
    memset(f, 0, w * h * 3 * sizeof(float));
    for (y = 0; y < h; y++) for (j = 0; j < 2; j++) {
        memcpy(row, (BYTE *)d.lpSurface + ((2 * y + j) * H / (2 * h)) * d.lPitch, W * bits / 8);
        for (x = 0; x < w; x++) for (i = 0; i < 2; i++) {
            BYTE *p = row + (2 * x + i) * W / (2 * w) * (bits / 8);
            DWORD v = bits == 16 ? *(WORD *)p : *(DWORD *)p;
            for (c = 0; c < 3; c++) f[(y * w + x) * 3 + c] += scale8(v, m[c]) / (4 * 255.0f);
        }
    }
    COM(surf, 32, unlock_fn)(surf, NULL);
    COM(dev, 9, scene_fn)(dev);
    int r = max(2, h / 60);
    for (i = 0; i < 3; i++) for (c = 0; c < 3; c++) {
        for (y = 0; y < h; y++) blur_line(f + y * w * 3 + c, w, 3, r, tmp);
        for (x = 0; x < w; x++) blur_line(f + x * 3 + c, h, w * 3, r, tmp);
    }
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {      /* Abendstimmung und dunkle Raender gleich mit hinein */
        float *v = f + (y * w + x) * 3, dx = (x + 0.5f) / w - 0.5f, dy = (y + 0.5f) / h - 0.5f;
        float k = 0.66f * (1 - 0.85f * clampf(dx * dx * 1.5f + dy * dy * 1.9f, 0, 1)), l = v[0] * 0.3f + v[1] * 0.59f + v[2] * 0.11f;
        over(px + y * w + x, rgb(0, 1), 1);
        Col o = {mixf(v[0], l, 0.12f) * k + 0.030f, mixf(v[1], l, 0.12f) * k * 0.90f + 0.012f, mixf(v[2], l, 0.12f) * k * 1.06f + 0.060f, 1};
        over(px + y * w + x, o, 1);
    }
    if (!img_make(&P.blur, px, w, h)) img_free(&P.blur);
    free(f); free(tmp); free(row); free(px);
    logf_("pause: hintergrund %dx%d (%d bit) in %lu ms", w, h, bits, GetTickCount() - t);
}

/* ---- Bilder ---- */
static float seg_d(float x, float y, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay, t = clampf(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy + 1e-6f), 0, 1);
    dx = x - ax - t * dx; dy = y - ay - t * dy;
    return sqrtf(dx * dx + dy * dy);
}
/* Zeichen auf einer Flaeche von -1..1 */
static float icon_d(int i, float x, float y) {
    float d = 9; int k;
    if (i == 0) {      /* Weiter: Dreieck */
        d = max(-x - 0.45f, max(x * 0.5f + y * 0.866f, x * 0.5f - y * 0.866f) - 0.36f) - 0.06f;
    } else if (i == 1) {      /* Optionen: drei Regler */
        static const float at[3] = {0.35f, -0.35f, 0.15f};
        for (k = 0; k < 3; k++) {
            float ly = -0.58f + 0.58f * k, kx = x - at[k], ky = y - ly, r = sqrtf(kx * kx + ky * ky);
            d = min(d, max(seg_d(x, y, -0.78f, ly, 0.78f, ly) - 0.075f, 0.30f - r));
            d = min(d, fabsf(r - 0.17f) - 0.075f);
        }
    } else if (i == 2) {      /* Beenden: Tuer mit Pfeil */
        d = min(seg_d(x, y, 0.05f, -0.74f, -0.70f, -0.74f), min(seg_d(x, y, -0.70f, -0.74f, -0.70f, 0.74f), seg_d(x, y, -0.70f, 0.74f, 0.05f, 0.74f)));
        d = min(d, min(seg_d(x, y, -0.20f, 0, 0.78f, 0), min(seg_d(x, y, 0.78f, 0, 0.44f, -0.34f), seg_d(x, y, 0.78f, 0, 0.44f, 0.34f)))) - 0.09f;
    } else if (i == 4) {      /* Knopf der Regler */
        d = sqrtf(x * x + y * y) - 0.85f;
    } else {      /* Feinde: gekreuzte Saebel */
        for (k = -1; k <= 1; k += 2) {
            float X = x * k, bow = 0.16f * (1 - 4 * (X - 0.15f) * (X - 0.15f));
            d = min(d, seg_d(X, y + max(bow, 0), -0.34f, 0.36f, 0.72f, -0.70f) - 0.085f);
            d = min(d, seg_d(X, y, -0.56f, 0.10f, -0.12f, 0.58f) - 0.065f);
            d = min(d, seg_d(X, y, -0.34f, 0.36f, -0.66f, 0.70f) - 0.085f);
        }
    }
    return d;
}
static int bake_icon(Img *im, int i) {
    int n = max(24, (int)(6.0f * su)), x, y, ok; float s = n / 2.0f;
    DWORD *px = calloc(n * n, 4);
    for (y = 0; y < n; y++) for (x = 0; x < n; x++) {
        float d = icon_d(i, ((x + 0.5f) / s - 1) * 1.15f, ((y + 0.5f) / s - 1) * 1.15f) * s / 1.15f;
        over(px + y * n + x, rgb(0x180820, 0.5f), 1 - smooth(-0.1f * s, 0.14f * s, d));
        over(px + y * n + x, mixc(rgb(0xFFFFFF, 1), rgb(0xF0DCC0, 1), (float)y / n), in(d));
    }
    ok = img_make(im, px, n, n);
    free(px);
    return ok;
}
#define GLASS 26
static int pause_ready(void) {
    int i;
    if (!save_ready()) return 0;
    if (P.W != UI_W || P.H != UI_H || P.dd != (void *)I32(0x4af684)) {
        DWORD t = GetTickCount(), w[16];
        memset(w, 255, sizeof w);
        P.W = UI_W; P.H = UI_H; P.dd = (void *)I32(0x4af684);
        img_free(&P.blur);
        P.ok = bake_panel(&P.glass, GLASS, GLASS, 2.8f, 0x2E2450, 0x0E0920, 0.62f, 0) && bake_panel(&P.pill, 20, 11, 2.2f, 0xC9781E, 0x6E300C, 0.92f, 1)
            && bake_panel(&P.cap, 6, 4, 0.9f, 0x4A3F66, 0x1E1734, 0.95f, 0) && img_make(&P.white, w, 4, 4);
        for (i = 0; i < 5 && P.ok; i++) P.ok = bake_icon(&P.icon[i], i);
        logf_("pause: bilder %d in %lu ms", P.ok, GetTickCount() - t);
    }
    return P.ok;
}

/* ---- Zeichnen ---- */
/* Tafel beliebiger Groesse: Ecken bleiben, Mitte wird gedehnt (Einheiten; r = Ecke) */
static void nine(Img *im, float r, float x, float y, float w, float h, float alpha) {
    float c = floorf((r + 1.6f) * su), m = 1.6f * su, X[4], Y[4], U[4], V[4]; int i, j;
    if (!im->mat || alpha < 0.004f) return;
    X[0] = floorf(sox + x * su - m); X[3] = floorf(sox + (x + w) * su + m); Y[0] = floorf(y * su - m); Y[3] = floorf((y + h) * su + m);
    X[1] = X[0] + c; X[2] = X[3] - c; Y[1] = Y[0] + c; Y[2] = Y[3] - c;
    U[0] = V[0] = 0; U[1] = V[1] = c; U[2] = im->w - c; U[3] = im->w; V[2] = im->h - c; V[3] = im->h;
    for (j = 0; j < 3; j++) for (i = 0; i < 3; i++)
        quad(&im->mat[0], X[i] - 0.5f, Y[j] - 0.5f, X[i + 1] - 0.5f, Y[j + 1] - 0.5f, U[i] / im->tw, V[j] / im->th, U[i + 1] / im->tw, V[j + 1] / im->th, shade(alpha), BLEND);
}
static void bar(float x, float y, float w, float h, DWORD color) {
    if (w > 0) quad(&P.white.mat[0], sox + x * su, y * su, sox + (x + w) * su, (y + h) * su, 0.25f, 0.25f, 0.75f, 0.75f, color, BLEND);
}
static void glow_at(float x, float y, float rx, float ry, DWORD c) {
    quad(&g_dot.mat[0], sox + (x - rx) * su, (y - ry) * su, sox + (x + rx) * su, (y + ry) * su, 0, 0, 64.0f / g_dot.tw, 64.0f / g_dot.th, c, GLOW);
}
/* Bild des Spiels, h Einheiten hoch; die Pixel des Spiels sind 0,625 mal so breit wie hoch */
static void picture(int no, float cx, float cy, float h, float alpha) {
    int s = small_get(no); float w;
    if (s < 0) return;
    w = h * g_small[s].w / g_small[s].h * 0.625f;
    img_draw(&g_small[s].im, sox + (cx - w / 2) * su, (cy - h / 2) * su, w * su, h * su, shade(alpha));
}
static float part(float p, float from) { p = clampf((p - from) / (1 - from), 0, 1); return 1 - (1 - p) * (1 - p) * (1 - p); }

static void pause_stat(int row, int no, const WCHAR *name, int have, int all, float a, float dx) {
    float x = 97 + dx, y = 21.5f + 9.0f * row, k; WCHAR s[32];
    if (all <= 0 || all > 999) wsprintfW(s, L"%d", have); else wsprintfW(s, L"%d / %d", have, all);
    fit(s, x + 64, y - 0.4f, 4.4f, 24, all > 0 && have >= all ? T_GOLD : T_CREAM, 2, a);
    fit(name, x + 10, y + 0.1f, 3.9f, 36, T_CREAM, 0, a);
    if (no) picture(no, x + 4, y + 3.3f, 6.6f, a);
    else img_draw(&P.icon[3], sox + (x + 1) * su, (y + 0.2f) * su, 6 * su, 6 * su, tint(a, 0xFFD890));
    k = all > 0 && all <= 999 ? clampf(have / (float)all, 0, 1) : 0;
    bar(x + 10, y + 6.1f, 54 * k * part(a, 0), 0.8f, tint(a, 0xFFC24A));
    bar(x + 10, y + 6.1f, 54, 0.8f, tint(0.55f * a, 0x08040F));
}

static void pause_cap(float x, float y, const WCHAR *key, const WCHAR *what, float room, float a) {
    float w = 0, cw;
    text(key, 2.7f * su, T_CREAM, &w);
    cw = max(w / su + 2.2f, 4.0f);
    draw_text(key, sox + (x + cw / 2) * su, (y + 0.15f) * su, 2.7f * su, T_CREAM, 1, a);
    nine(&P.cap, 0.9f, x, y, cw, 4.0f, a);
    draw_text(what, sox + (x + room) * su, (y + 0.15f) * su, 2.8f * su, T_DIM, 0, a);
}

static void pause_draw(float p, int options) {
    WCHAR s[96], t[64]; int i, sel = -1; float a, dx, t0 = (GetTickCount() - P.start) / 1000.0f;
    POINT c; RECT r; HWND hw = game_window(); float tx = 0, ty = 0;
    for (i = 0; i < 3; i++) if (pause_sel[i] == SEL) sel = i;
    if (sel < 0) sel = 0;
    P.menu += ((SUB != 1) - P.menu) * 0.35f; P.opt += ((SUB == 1) - P.opt) * 0.35f; P.ask += ((SUB == 4) - P.ask) * 0.35f;
    P.hy += (sel - P.hy) * 0.40f;
    if (SUB == 4 && p > 0.5f) question(str_at(0x4a8da4), str_at(0x4a8da8), I32(0x52bd74));

    /* Optionen: die Texte des Spiels stehen schon in der Liste */
    a = p * P.opt;
    if (options) hint(loc(L"Pfeile oder Maus w\x00E4hlen und verstellen  \x00B7  Esc geht zur\x00FC" L"ck", L"Arrows or mouse to choose and adjust  \x00B7  Esc goes back"));
    if (options && P.row[3] > P.row[1]) {      /* Markierung hinter dem gewaehlten Eintrag */
        float *w = P.row, *v = P.pos, m = 2.6f * su; int k;
        for (k = 0; k < 4; k++) v[k] = v[3] > v[1] ? v[k] + (w[k] - v[k]) * 0.45f : w[k];
        nine(&P.pill, 2.2f, (v[0] - 1.6f * m - sox) / su, (v[1] + v[3]) / 2 / su - 4.4f, (v[2] - v[0] + 3.2f * m) / su, 8.8f, a);
        glow_at((v[0] + v[2]) / 2 / su - sox / su, (v[1] + v[3]) / 2 / su, (v[2] - v[0]) / su * 0.7f, 11, gold(a * (0.22f + 0.08f * wave(t0 * 2.4f))));
    } else P.pos[3] = P.pos[1] = 0;
    nine(&P.glass, 2.8f, 14, 8.5f + 4 * (1 - P.opt), 150, 81, a);

    float dim = P.menu * (1 - 0.72f * P.ask);
    /* links: Ueberschrift und Menue */
    a = part(p, 0) * dim; dx = -16 * (1 - part(p, 0)) - 10 * (1 - P.menu);
    if (a > 0.01f) {
        widen(str_at(0x4a8d54), s);
        fit(s, 13 + dx, 8.5f, 13, 62, T_GOLD, 0, a);
        place_name(I32(0x4b25cc), I32(0x4b25d0), I32(0x4b25d8) == 1, s, t);
        if (t[0]) { wcscat(s, L"  \x00B7  "); wcscat(s, t); }
        fit(s, 13.5f + dx, 25.5f, 4.4f, 62, T_CREAM, 0, a);
        bar(13.5f + dx, 32.6f, 30 * part(p, 0.2f), 0.28f, tint(a, 0xFFC24A));
        for (i = 0; i < 3; i++) {
            static const int str[3] = {0x4a8d84, 0x4a8d68, 0x4a8d90};
            float q = part(p, 0.10f + 0.12f * i), b = q * dim, y = 40 + 13.0f * i, d = -14 * (1 - q) - 10 * (1 - P.menu);
            P.on[i] += ((i == sel) - P.on[i]) * 0.35f;
            d += 1.6f * P.on[i];
            widen(str_at(str[i]), s);
                        fit(s, 29 + d, y + 1.3f, 6.2f, 42, i == sel ? T_NUM : T_CREAM, 0, b);
            img_draw(&P.icon[i], sox + (17.5f + d) * su, (y + 2.4f) * su, 6.2f * su, 6.2f * su, tint(b * mixf(0.75f, 1, P.on[i]), P.on[i] > 0.5f ? 0xFFFFFF : 0xF0E2D0));
            if (SUB == 0 && PHASE == 2) zone(sox + 12 * su, (y - 1) * su, 62 * su, 13 * su, Z_PAUSE + i);
        }
        /* gleitende Markierung mit atmendem Leuchten und durchlaufendem Glanz */
        float hy = 40 + 13 * P.hy, g = fmodf(t0 * 0.32f, 1.5f), k = a * part(p, 0.3f);
        if (g < 1) glow_at(20 + 46 * g + dx, hy + 5.5f, 7, 4.8f, gold(0.34f * k * sinf(g * 3.14f)));
        nine(&P.pill, 2.2f, 13 + dx, hy, 60, 11, k);
        glow_at(43 + dx, hy + 5.5f, 44, 15, gold(k * (0.26f + 0.10f * wave(t0 * 2.4f))));
        nine(&P.glass, 2.8f, 10.5f + dx, 37.5f, 65, 42, a);
    }
    /* rechts oben: Fortschritt im Level und Gegenstaende */
    a = part(p, 0.15f) * dim; dx = 18 * (1 - part(p, 0.15f)) + 10 * (1 - P.menu);
    if (a > 0.01f) {
        int apple = 0x39 + (I32(0x4b25a4) >> 12), n[6] = {I32(0x52bdc0) & 0xFFFF, *(WORD *)0x52bddc, I32(0x4b25a8) >> 12, *(WORD *)0x52bdd6, *(WORD *)0x52bdd8, *(WORD *)0x52bdda};
        int pic[6] = {0x1d, apple > 0x39 && apple < 0x3d ? apple : 0x3a, 3, 0x3d, 0x3e, 0x3f};
        fit(loc(L"In diesem Level", L"In this level"), 97 + dx, 13.6f, 5.0f, 64, T_GOLD, 0, a);
        widen(str_at(0x4a8e28), s); pause_stat(0, 0x1b, s, *(WORD *)0x52bdd0, I32(0x52bd9c), a, dx);
        widen(str_at(0x4a8e2c), s); pause_stat(1, 0x1c, s, I32(0x4b25b0), I32(0x52af40), a, dx);
        widen(str_at(0x4a8e30), s); pause_stat(2, 0, s, I32(0x4b258c), I32(0x52bd7c), a, dx);
        for (i = 0; i < 6; i++) {      /* was fehlt, bleibt blass */
            float x = 102.4f + 10.75f * i + dx, b = a * (n[i] > 0 ? 1 : 0.26f);
            wsprintfW(s, L"%d", n[i]);
            draw_text(s, sox + (x + 3.0f) * su, 55.0f * su, 3.6f * su, n[i] > 0 ? T_NUM : T_DIM, 1, b);
            picture(pic[i], x - 0.6f, 53.3f, 7.4f, b);
            bar(x - 4.9f, 48.9f, 9.8f, 10.2f, tint(0.30f * a, 0x08040F));
        }
        nine(&P.glass, 2.8f, 92 + dx, 11, 74, 51, a);
    }
    /* rechts unten: Tasten */
    a = part(p, 0.30f) * dim; dx = 20 * (1 - part(p, 0.30f)) + 10 * (1 - P.menu);
    if (a > 0.01f) {
        float x = 95.5f + dx, x2 = 126.5f + dx, y = 67.0f;
        pause_cap(x, y, L"W A S D", loc(L"Laufen", L"Move"), 15.2f, a);
        pause_cap(x, y + 4.9f, loc(L"Leertaste", L"Space"), loc(L"Springen", L"Jump"), 15.2f, a);
        pause_cap(x, y + 9.8f, loc(L"Umschalt", L"Shift"), loc(L"Rutschen", L"Slide"), 15.2f, a);
        pause_cap(x, y + 14.7f, L"G", loc(L"Schleichen", L"Sneak"), 15.2f, a);
        pause_cap(x2, y, loc(L"Linksklick", L"Left click"), loc(L"Angreifen", L"Attack"), 17.5f, a);
        pause_cap(x2, y + 4.9f, loc(L"Rechtsklick", L"Right click"), loc(L"Blocken", L"Block"), 17.5f, a);
        pause_cap(x2, y + 9.8f, L"E", loc(L"Aktion, S\x00E4" L"bel", L"Action, sabre"), 17.5f, a);
        pause_cap(x2, y + 14.7f, L"F", loc(L"Umsehen", L"Look around"), 17.5f, a);
        nine(&P.glass, 2.8f, 92 + dx, 64.5f, 74, 23.5f, a);
    }
    if (SUB == 0 && p > 0.9f) hint(loc(L"Klick oder Enter w\x00E4hlt  \x00B7  Esc spielt weiter", L"Click or Enter selects  \x00B7  Esc resumes"));

    /* Hintergrund folgt dem Zeiger ein wenig */
    if (hw && GetForegroundWindow() == hw && GetCursorPos(&c) && ScreenToClient(hw, &c) && GetClientRect(hw, &r) && PtInRect(&r, c)) { tx = c.x / (float)r.right - 0.5f; ty = c.y / (float)r.bottom - 0.5f; }
    P.px += (tx - P.px) * 0.06f; P.py += (ty - P.py) * 0.06f;
    if (p > 0.6f) draw_dust(100 + t0);
    if (P.blur.mat) img_draw(&P.blur, -0.02f * UI_W - P.px * 0.03f * UI_W, -0.02f * UI_H - P.py * 0.03f * UI_H, 1.04f * UI_W, 1.04f * UI_H, shade(p));
    else quad(&P.white.mat[0], 0, 0, UI_W, UI_H, 0.25f, 0.25f, 0.75f, 0.75f, tint(0.72f * p, 0x10081C), BLEND);
}

/* ---- Ablauf ---- */
typedef void (__cdecl *void_fn)(void);
static void_fn real_pmenu, real_pframe;
static int g_pause_ui, g_pause_opt, g_in_opt;      /* neues Menue aktiv; Optionen in diesem Bild gezeichnet */

/* Regler in den Koordinaten des Spiels; options_place vergroessert sie mit */
static int pause_slider(int x, int y, int width, float span, float value, int knob) {
    float sx = UI_W / 512.0f, sy = UI_H / 240.0f, l = x * sx, w = width * sx, c = (y + (OPT_SLIDE)) * sy, h = 1.5f * sy, r = 5.0f * sy, at;
    if (!g_in_opt) return 0;
    value = clampf(value, 0, 1);
    at = l + (8 + value * span + 4 * knob) * sx;
    img_draw(&P.icon[4], at - r, c - r, 2 * r, 2 * r, tint(1, 0xFFC850));
    quad(&P.white.mat[0], l, c - h, at, c + h, 0.25f, 0.25f, 0.75f, 0.75f, tint(1, 0xFFB030), BLEND);
    quad(&P.white.mat[0], l, c - h, l + w, c + h, 0.25f, 0.25f, 0.75f, 0.75f, tint(0.8f, 0x0A0512), BLEND);
    quad(&P.white.mat[0], l - 1, c - h - 1, l + w + 1, c + h + 1, 0.25f, 0.25f, 0.75f, 0.75f, tint(0.9f, 0x9A6A28), BLEND);
    return 1;
}


static void pause_beep(void) { ((int (__cdecl *)(int, int, int))0x472160)(0, -0x80, 8); }

/* Optionen des Spiels sitzen im kleinen Ausschnitt: groesser und mittig aufs Glas setzen */
static void options_place(Poly *to, Poly *end) {
    float sx = UI_W / 512.0f, sy = UI_H / 240.0f, top = 1e9f; int i; Poly *p;
    for (p = to; p && p != end; p = p->next) {
        for (i = 0; i < p->n; i++) {
            p->v[i].x = (p->v[i].x - OPT_X * sx) * OPT_K + 256 * sx;
            p->v[i].y = (p->v[i].y - OPT_Y * sy) * OPT_K + OPT_TO * sy;
        }
        if (p->mat == &g_atlas) top = min(top, p->v[0].y);
    }
    P.row[0] = P.row[1] = 1e9f; P.row[2] = P.row[3] = -1e9f;
    for (p = to; p && p != end; p = p->next) if (p->mat == &g_atlas && p->n == 4) {
        int k = p->v[0].color >> 8 & 255, head = p->v[0].y < top + 12 * sy;
        DWORD c = k < 100 ? p->v[0].color : head ? 0xFFFFC850 : k > 245 ? 0xFFFFFFFF : 0xFFC9B9C0;      /* Ueberschrift, gewaehlt, uebrige; der Schatten bleibt */
        p->flags &= ~4;
        for (i = 0; i < 4; i++) p->v[i].color = (p->v[i].color & 0xFF000000) | (c & 0xFFFFFF);
        if (!head && k > 245) {
            P.row[0] = min(P.row[0], p->v[0].x); P.row[1] = min(P.row[1], p->v[0].y); P.row[2] = max(P.row[2], p->v[2].x); P.row[3] = max(P.row[3], p->v[2].y);
        }
    }
}

static void __cdecl hookPMenu(void) {
    Poly *old = UI_LIST; int sub = SUB, i, sel = 0, mode = I32(0x52aee4);
    g_pause_ui = PHASE == 2 && mode != 0 && mode != 1 && pause_ready();
    if (!g_pause_ui) { real_pmenu(); return; }
    if (sub == 0 || sub == 4) {
        read_mouse();
        if (sub == 4) {
            if ((g_hot == Z_YES || g_hot == Z_NO) && (g_moved || g_hit)) I32(0x52bd74) = g_hot == Z_YES;
            if (g_hit == Z_YES || g_hit == Z_NO) PAD |= 0x4000;
        } else {
            for (i = 0; i < 3; i++) if (pause_sel[i] == SEL) sel = i;
            int was = sel;
            if (PAD & 0x10) sel = (sel + 2) % 3;
            if (PAD & 0x40) sel = (sel + 1) % 3;
            if (g_hot >= Z_PAUSE && g_hot < Z_PAUSE + 3 && (g_moved || g_hit)) sel = g_hot - Z_PAUSE;
            PAD &= ~0x50;
            if (sel != was) { SEL = pause_sel[sel]; pause_beep(); }
            if (g_hit >= Z_PAUSE && g_hit < Z_PAUSE + 3) PAD |= 0x4000;
        }
    } else {
        g_ui_click = 0;
        g_opt_seen = g_back_tick = GetTickCount() | 1;
    }
    g_in_opt = sub == 1;
    real_pmenu();
    g_in_opt = 0;
    g_pause_opt = sub == 1 && SUB == 1;
    if (g_pause_opt) options_place(UI_LIST, old); else UI_LIST = old;
}

static void __cdecl hookPFrame(void) {
    static DWORD lists[3 * 0x800]; float p; int options = g_pause_opt; DWORD now = GetTickCount();
    g_pause_opt = 0;
    if (I32(0x4ae004) || !pause_ready()) { real_pframe(); return; }
    if (now - P.seen > 300 || PHASE == 1) {      /* frisch geoeffnet */
        P.menu = 1; P.opt = P.ask = P.hy = 0; P.on[0] = 1; P.on[1] = P.on[2] = 0; P.start = now;
        g_ui_click = 0; g_want_scene = 1;
        img_free(&P.blur);
    }
    P.seen = now;
    memcpy(lists, (void *)0x524ec0, sizeof lists);      /* die schwarzen Balken des Originals liegen in tieferen Ebenen */
    real_pframe();
    memcpy((void *)0x524ec0, lists, sizeof lists);
    ((void (__cdecl *)(int, int, int, int))0x414130)(0, 0, 0x200, 0xf0);      /* Szene bleibt im Vollbild */
    p = clampf((0xf0 - I32(0x52b208)) / 80.0f, 0, 1);
    if (PAUSED) pause_draw(p, options);
}

static void pause_init(void) {
    static const BYTE mOld[5] = {0xA1, 0xE4, 0xAE, 0x52, 0x00}, fOld[5] = {0xA1, 0xE8, 0xBD, 0x52, 0x00};
    real_pmenu = (void_fn)detour(0x429180, mOld, sizeof mOld, (void *)hookPMenu);
    if (real_pmenu) real_pframe = (void_fn)detour(0x42a8b0, fOld, sizeof fOld, (void *)hookPFrame);
    if (!real_pframe) logf_("pause: unbekannte Aladdin.exe");
}
static int g_pause_new(void) { return g_pause_ui; }
