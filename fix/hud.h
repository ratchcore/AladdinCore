/* Lebensanzeige in Bildschirmaufloesung. Das Spiel rechnet weiter, wir ersetzen nur seine Bilder:
   alle Bildchen der Anzeige laufen ueber 0x438040 / 0x438d50 und sind an der Ruecksprungadresse zu erkennen. */

/* ---- Malen mit Abstandsfunktionen: jede Kante ist auf jeder Aufloesung glatt ---- */
typedef struct { float r, g, b, a; } Col;
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }
static float smooth(float a, float b, float v) { v = clampf((v - a) / (b - a), 0, 1); return v * v * (3 - 2 * v); }
static Col rgb(DWORD c, float a) { Col o = {(c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f, a}; return o; }
static Col mixc(Col a, Col b, float t) { Col o = {mixf(a.r, b.r, t), mixf(a.g, b.g, t), mixf(a.b, b.b, t), mixf(a.a, b.a, t)}; return o; }
static void over(DWORD *p, Col c, float cover) {
    float a = clampf(c.a * cover, 0, 1), old = (*p >> 24) / 255.0f, n = a + old * (1 - a);
    if (a <= 0 || n <= 0) return;
    float k = a / n;
    int r = (int)(mixf((*p >> 16 & 255) / 255.0f, clampf(c.r, 0, 1), k) * 255 + 0.5f), g = (int)(mixf((*p >> 8 & 255) / 255.0f, clampf(c.g, 0, 1), k) * 255 + 0.5f),
        b = (int)(mixf((*p & 255) / 255.0f, clampf(c.b, 0, 1), k) * 255 + 0.5f);
    *p = (DWORD)(n * 255 + 0.5f) << 24 | r << 16 | g << 8 | b;
}
static float box_d(float x, float y, float x0, float y0, float x1, float y1, float r) {
    float qx = fabsf(x - (x0 + x1) / 2) - (x1 - x0) / 2 + r, qy = fabsf(y - (y0 + y1) / 2) - (y1 - y0) / 2 + r;
    float ax = max(qx, 0.0f), ay = max(qy, 0.0f);
    return sqrtf(ax * ax + ay * ay) + min(max(qx, qy), 0.0f) - r;
}
static float in(float d) { return clampf(0.5f - d, 0, 1); }       /* d in Pixeln: Deckung der Innenseite */

/* Goldleiste entlang d = 0, halbe Breite t; nx,ny = Richtung nach aussen */
static void gold_edge(DWORD *p, float d, float t, float nx, float ny) {
    float c = in(fabsf(d) - t), q = clampf(d / t, -1, 1), z = sqrtf(1 - q * q * 0.92f), l;
    if (c <= 0) return;
    l = (nx * q * -0.42f + ny * q * -0.78f) + z * 0.52f;
    Col col = l < 0.35f ? mixc(rgb(0x4A2506, 1), rgb(0xC07A16, 1), clampf(l / 0.35f, 0, 1)) :
              l < 0.72f ? mixc(rgb(0xC07A16, 1), rgb(0xFFCB52, 1), (l - 0.35f) / 0.37f) : mixc(rgb(0xFFCB52, 1), rgb(0xFFF8DC, 1), clampf((l - 0.72f) / 0.24f, 0, 1));
    over(p, col, c);
}

/* ---- Bilder des Spiels ---- */
typedef struct { WORD fl; signed char mat, x; float u0, u1, v0, v1; } Sprite;
static DWORD *sprite_px(int no, int *sw, int *sh) {
    int w, h, x, y;
    if (!I32(0x52fda0) || !I32(0x4adf94)) return NULL;
    Sprite *s = (Sprite *)(I32(0x4adf94) + 20 * (I32(0x52fda0) + 2 * no));
    DWORD *all = s->mat >= 0 && s->mat < I32(0x4adf90) ? read_tex(&(*(Mat **)0x4adf8c)[s->mat], &w, &h) : NULL, *out;
    if (!all) return NULL;
    int x0 = (int)(s->u0 * w + 0.5f), y0 = (int)(s->v0 * h + 0.5f), x1 = (int)(s->u1 * w + 0.5f), y1 = (int)(s->v1 * h + 0.5f);
    if (x0 < 0 || y0 < 0 || x1 > w || y1 > h || x1 - x0 < 2 || y1 - y0 < 2) { free(all); return NULL; }
    *sw = x1 - x0; *sh = y1 - y0;
    out = malloc(*sw * *sh * 4);
    for (y = y0; y < y1; y++) for (x = x0; x < x1; x++) out[(y - y0) * *sw + x - x0] = all[y * w + x];
    free(all);
    return out;
}
static DWORD hash_px(const DWORD *p, int n) { DWORD h = 2166136261u; while (n--) h = (h ^ *p++) * 16777619u; return h; }

/* Gezeichnete Figuren hochrechnen: Farben zu wenigen Flaechen zusammenfassen und deren Grenzen
   einzeln glaetten. Ergibt klare Konturen wie bei einer Vektorzeichnung statt Pixelbrei. */
#define TOON 12
static DWORD *make_toon(const DWORD *in, int w, int h) {
    int n = w * h, N = n * HD * HD, i, k, c, round;
    float mid[TOON][3], keep = g_soft, *f = malloc(sizeof(float) * n), *sum = calloc(N, sizeof(float)), *rgbs[3], *clear = NULL;
    BYTE *of = malloc(n); DWORD *out = malloc(N * 4);
    for (c = 0; c < 3; c++) rgbs[c] = calloc(N, sizeof(float));
    for (k = 0; k < TOON; k++) {               /* Startfarben: jeweils die, die am weitesten weg liegt */
        float best = -1; int at = 0;
        for (i = 0; i < n; i++) if (in[i] >> 24 > 127) {
            float d = 1e9f; int j;
            for (j = 0; j < k; j++) { float e = 0; for (c = 0; c < 3; c++) { float q = (in[i] >> (16 - 8 * c) & 255) - mid[j][c]; e += q * q; } d = min(d, e); }
            if (d > best) { best = d; at = i; }
        }
        for (c = 0; c < 3; c++) mid[k][c] = (float)(in[at] >> (16 - 8 * c) & 255);
    }
    for (round = 0; round < 8; round++) {
        float add[TOON][4] = {{0}};
        for (i = 0; i < n; i++) {
            float d = 1e9f;
            if (in[i] >> 24 < 128) { of[i] = 255; continue; }
            for (k = 0; k < TOON; k++) { float e = 0; for (c = 0; c < 3; c++) { float q = (in[i] >> (16 - 8 * c) & 255) - mid[k][c]; e += q * q; } if (e < d) { d = e; of[i] = k; } }
            for (c = 0; c < 3; c++) add[of[i]][c] += in[i] >> (16 - 8 * c) & 255;
            add[of[i]][3]++;
        }
        for (k = 0; k < TOON; k++) if (add[k][3] > 0) for (c = 0; c < 3; c++) mid[k][c] = add[k][c] / add[k][3];
    }
    g_soft = 0.60f;
    for (k = 0; k <= TOON; k++) {
        float *big; int any = 0;
        for (i = 0; i < n; i++) { f[i] = k < TOON ? of[i] == k : of[i] == 255; any |= f[i] > 0; }
        if (!any) continue;
        big = enlarge(f, w, h, 1);
        for (i = 0; i < N; i++) { float v = max(big[i], 0.0f); v *= v; v = v * v * v; big[i] = v; sum[i] += v; if (k < TOON) for (c = 0; c < 3; c++) rgbs[c][i] += v * mid[k][c]; }
        if (k == TOON) clear = big; else free(big);
    }
    g_soft = keep;
    for (i = 0; i < N; i++) {
        float s = sum[i] + 1e-12f, gone = clear ? clear[i] / s : 0, solid = max(sum[i] - (clear ? clear[i] : 0), 1e-12f);
        out[i] = (DWORD)(clampf(1 - gone, 0, 1) * 255) << 24;
        for (c = 0; c < 3; c++) out[i] |= (DWORD)clampf(rgbs[c][i] / solid, 0, 255) << (16 - 8 * c);
    }
    for (c = 0; c < 3; c++) free(rgbs[c]);
    free(f); free(sum); free(clear); free(of);
    return out;
}

/* hochgerechnetes Bild auf die gewuenschte Groesse bringen */
static int scale_into(DWORD *to, int W, int H, const DWORD *px, int w, int h, float dx, float dy, float dw, float dh) {
    Canvas c; void *src; int i;
    DWORD *big = make_toon(px, w, h);
    if (!canvas(&c, W, H)) { free(big); return 0; }
    GdipCreateBitmapFromScan0(w * HD, h * HD, w * HD * 4, ARGB32, (BYTE *)big, &src);
    GdipDrawImageRectRect(c.g, src, dx, dy, dw, dh, 0, 0, w * HD, h * HD, 2, NULL, NULL, NULL);
    GdipDisposeImage(src); free(big);
    for (i = 0; i < W * H; i++) to[i] = c.px[i];
    canvas_close(&c);
    return 1;
}

/* ---- Text in beliebiger Groesse, je Zeichenkette eine Textur ---- */
enum { T_CREAM, T_GOLD, T_DIM, T_NUM };
static struct { WCHAR s[96]; int size, style, W; DWORD used; Img im; float cx; } g_texts[72];
static Img *text(const WCHAR *s, float size, int style, float *width) {
    static const DWORD col[4][2] = {{0xFFFFF6E6, 0xFFE6CFB4}, {0xFFFFF3C4, 0xFFF7A823}, {0xFFB9A9B0, 0xFF93818C}, {0xFFFFFFFF, 0xFFFFE9B8}};
    DWORD now = GetTickCount();
    int i, slot = 0, k;
    for (i = 0; i < 72; i++) {
        if (g_texts[i].im.mat && g_texts[i].size == (int)size && g_texts[i].style == style && g_texts[i].W == UI_W && !wcscmp(g_texts[i].s, s)) {
            g_texts[i].used = now; if (width) *width = g_texts[i].cx; return &g_texts[i].im;
        }
        if (!g_texts[i].im.mat) { if (g_texts[slot].im.mat) slot = i; }
        else if (g_texts[slot].im.mat && g_texts[i].used < g_texts[slot].used) slot = i;
    }
    if (width) *width = 0;
    if (!gdip() || !*s) return NULL;
    RectG at = {0, 0, 0, 0}, r; void *p, *b, *pen; Canvas c;
    float m = size * 0.35f;
    GdipCreatePath(0, &p); GdipAddPathString(p, s, -1, g_family, 1, size, &at, g_typo);
    GdipGetPathWorldBounds(p, &r, NULL, NULL); GdipDeletePath(p);
    if (r.w < 1) return NULL;
    at.x = m - r.x; at.y = m;
    GdipCreatePath(0, &p); GdipAddPathString(p, s, -1, g_family, 1, size, &at, g_typo);
    if (!canvas(&c, (int)(r.w + 2 * m), (int)(size * 1.4f + 2 * m))) return NULL;
    for (k = 6; k > 0; k--) {
        GdipCreatePen1(style == T_GOLD ? 0x0EFFA028 : 0x18100418, k * size * 0.055f, 2, &pen); GdipSetPenLineJoin(pen, 2);
        GdipDrawPath(c.g, pen, p); GdipDeletePen(pen);
    }
    GdipCreatePen1(style == T_NUM ? 0xFF2A0406 : 0xC0180820, size * (style == T_NUM ? 0.16f : 0.06f), 2, &pen); GdipSetPenLineJoin(pen, 2);
    GdipDrawPath(c.g, pen, p); GdipDeletePen(pen);
    RectG lr = {0, at.y + size * 0.3f, 8, size * 0.8f};
    GdipCreateLineBrushFromRect(&lr, col[style][0], col[style][1], 1, 3, &b);
    GdipFillPath(c.g, b, p); GdipDeleteBrush(b); GdipDeletePath(p);
    k = img_make(&g_texts[slot].im, c.px, c.w, c.h);
    canvas_close(&c);
    if (!k) return NULL;
    wcsncpy(g_texts[slot].s, s, 95); g_texts[slot].size = (int)size; g_texts[slot].style = style; g_texts[slot].W = UI_W;
    g_texts[slot].used = now; g_texts[slot].cx = r.w;
    if (width) *width = r.w;
    return &g_texts[slot].im;
}
/* align 0 links, 1 mittig, 2 rechts; y = Oberkante der Zeile */
static float draw_text(const WCHAR *s, float x, float y, float size, int style, int align, float alpha) {
    float w; Img *im = text(s, size, style, &w);
    if (im) img_draw(im, x - align * w / 2 - size * 0.35f, y - size * 0.35f, im->w, im->h, shade(alpha));
    return w;
}

/* ---- Anzeige ---- */
#define FULL 0x80000
typedef struct {
    Img back, fill, trail, front, badge;
    int W, H, tried; DWORD hash, seen, hit; void *dd;
    float shown, late, value;
} Hud;
static Hud g_hud[2];           /* 0 Aladdin, 1 Gegner */
/* Masse in Hundertsteln der Bildhoehe */
#define HUD_R 7.6f             /* Medaillon */
#define HUD_L 35.0f            /* sichtbarer Balken */
#define HUD_B 2.35f            /* halbe Balkenhoehe */
#define HUD_M 2.5f             /* Rand fuer den Schatten */

static int hud_bake(Hud *h, int enemy, int portrait) {
    float u = UI_H / 100.0f, ew = 0.55f * u, R = HUD_R * u, B = HUD_B * u;
    int W = (int)((HUD_L + 2 * HUD_R + 2 * HUD_M) * u), H = (int)((2 * HUD_R + 2 * HUD_M) * u), x, y, w, hh, ok;
    DWORD *px = calloc(W * H, 4), *bar = calloc(W * H, 4), *front = calloc(W * H, 4), *pic = calloc(W * H, 4), *spr = sprite_px(portrait, &w, &hh);
    float mx = enemy ? (HUD_M + HUD_R) * u : W - (HUD_M + HUD_R) * u, my = H / 2.0f, by = my + 1.6f * u;
    float bx0 = enemy ? mx : HUD_M * u, bx1 = enemy ? W - HUD_M * u : mx;
    void *own;
    if (!enemy && !GdipCreateBitmapFromFile(L"portrait.png", &own)) {      /* grosses Portraet, falls vorhanden */
        Canvas c; UINT iw, ih;
        GdipGetImageWidth(own, &iw); GdipGetImageHeight(own, &ih);
        if (canvas(&c, W, H)) {
            GdipDrawImageRectRect(c.g, own, mx - R, my - R, 2 * R, 2 * R, 0, 0, iw, ih, 2, NULL, NULL, NULL);
            memcpy(pic, c.px, W * H * 4); canvas_close(&c);
        }
        GdipDisposeImage(own); free(spr);
    } else if (spr) {     /* Pixel des Spiels sind 0,625 mal so breit wie hoch */
        float k = 2 * R * 0.93f / max(w * 0.625f, (float)hh);
        float dw = w * 0.625f * k, dh = hh * k;
        scale_into(pic, W, H, spr, w, hh, mx - dw / 2, my - dh / 2, dw, dh);
        free(spr);
    }
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        DWORD *p = px + y * W + x, *f = front + y * W + x;
        float X = x + 0.5f, Y = y + 0.5f, dx = X - mx, dy = Y - my, r = sqrtf(dx * dx + dy * dy) + 1e-4f;
        float dc = r - R, db = box_d(X, Y, bx0, by - B, bx1, by + B, B), un = min(dc, db);
        /* Schatten und dunkles Glas */
        over(p, rgb(0x080210, 0.55f), 1 - smooth(-0.6f * u, 1.9f * u, min(dc, box_d(X, Y - 0.5f * u, bx0, by - B, bx1, by + B, B))));
        Col glass = mixc(rgb(0x0C1230, 0.86f), rgb(0x27305E, 0.86f), clampf((Y - by + B) / (2 * B), 0, 1));
        if (enemy) glass = mixc(rgb(0x2A0708, 0.86f), rgb(0x55161A, 0.86f), clampf((Y - by + B) / (2 * B), 0, 1));
        over(p, glass, in(db));
        /* Fuellung: weiss-graue Vorlage, Farbe steckt schon drin */
        float inner = box_d(X, Y, bx0 + ew * 1.3f, by - B + ew * 1.3f, bx1, by + B - ew * 1.3f, B - ew * 1.3f), t = clampf((Y - by) / (B - ew) * 0.5f + 0.5f, 0, 1);
        if (inner < 1) {
            Col a = enemy ? rgb(0xFFB08A, 1) : rgb(0xB6F1FF, 1), b = enemy ? rgb(0xF0342E, 1) : rgb(0x2E9BFF, 1), c = enemy ? rgb(0x7E0A16, 1) : rgb(0x173FB4, 1);
            Col col = t < 0.42f ? mixc(a, b, smooth(0, 0.42f, t)) : mixc(b, c, smooth(0.42f, 1, t));
            float s = X / u, vine = min(fabsf(Y - by - sinf(s * 0.95f) * 0.62f * u), fabsf(Y - by + sinf(s * 0.95f) * 0.62f * u));
            col = mixc(col, rgb(enemy ? 0xFFD8B8 : 0xDDF8FF, 1), 0.42f * (1 - smooth(0.05f * u, 0.30f * u, vine)));     /* Ranke wie im Original */
            col = mixc(col, rgb(0xFFFFFF, 1), 0.38f * (1 - smooth(0.0f, 0.10f, fabsf(t - 0.22f))));
            over(bar + y * W + x, col, in(inner));
        }
        /* Goldrahmen des Balkens, unter dem Medaillon verdeckt */
        float qx = X < bx0 + B ? X - bx0 - B : X > bx1 - B ? X - bx1 + B : 0, qy = Y - by, q = sqrtf(qx * qx + qy * qy) + 1e-4f;
        gold_edge(f, db + ew * 0.55f, ew, qx / q, qy / q);
        /* Medaillon */
        if (dc < 1) {
            Col in0 = enemy ? rgb(0xFFB46A, 1) : rgb(0xFFF3D2, 1), in1 = enemy ? rgb(0x5A0F1C, 1) : rgb(0xE39A3C, 1);
            over(f, mixc(in0, in1, smooth(0.15f, 1.05f, sqrtf(dx * dx + (dy + R * 0.25f) * (dy + R * 0.25f)) / R)), in(dc));
            over(f, rgb(0x3A1204, 0.55f), in(dc) * smooth(-2.0f * u, -0.4f * u, dc));
            DWORD g = pic[y * W + x];
            over(f, rgb(g, (g >> 24) / 255.0f), in(dc + 0.5f * u));
            over(f, rgb(0xFFFFFF, 0.20f), in(dc + 0.9f * u) * smooth(0.1f * R, -0.9f * R, dy) * in(r * 0 + sqrtf(dx * dx + (dy + R * 1.05f) * (dy + R * 1.05f)) - R * 1.05f));
        }
        gold_edge(f, dc + 0.1f * u, 0.80f * u, dx / r, dy / r);
        over(f, rgb(0x2A0E02, 0.75f), in(fabsf(dc + 1.05f * u) - 0.13f * u));
        over(f, rgb(0x2A0E02, 0.70f), in(fabsf(un - (dc < db ? 0.85f * u : 0.55f * ew + 0.05f * u)) - 0.10f * u));
    }
    ok = img_make(&h->back, px, W, H) && img_make(&h->fill, bar, W, H) && img_make(&h->front, front, W, H);
    for (x = 0; x < W * H; x++) if (bar[x] >> 24) bar[x] = (bar[x] & 0xFF000000) | 0xFFF0B0;
    ok = ok && img_make(&h->trail, bar, W, H);
    free(px); free(bar); free(front); free(pic);
    /* Plakette fuer die Leben */
    float br = 2.75f * u, S = 2 * br + 2 * u; int s = (int)S;
    px = calloc(s * s, 4);
    for (y = 0; y < s; y++) for (x = 0; x < s; x++) {
        float dx = x + 0.5f - S / 2, dy = y + 0.5f - S / 2, r = sqrtf(dx * dx + dy * dy) + 1e-4f, d = r - br;
        over(px + y * s + x, rgb(0x080210, 0.5f), 1 - smooth(-0.4f * u, 0.9f * u, d));
        over(px + y * s + x, mixc(rgb(0xE8443A, 1), rgb(0x6E0A14, 1), clampf(dy / br * 0.5f + 0.5f, 0, 1)), in(d));
        gold_edge(px + y * s + x, d + 0.2f * u, 0.42f * u, dx / r, dy / r);
    }
    ok = ok && img_make(&h->badge, px, s, s);
    free(px);
    h->W = W; h->H = H;
    return ok;
}

/* waagerechter Ausschnitt x0..x1 (Bildpixel) eines Bildes */
static void img_slice(Img *im, float x, float y, float x0, float x1, DWORD color, int flags) {
    if (!im->mat || x1 <= x0) return;
    quad(&im->mat[0], x + x0 - 0.5f, y - 0.5f, x + x1 - 0.5f, y + im->h - 0.5f, x0 / im->tw, 0, x1 / im->tw, (float)im->h / im->th, color, flags);
}

static int hud_ready(Hud *h, int enemy, int portrait) {
    if (!g_dot.mat && !bake_dot()) return 0;
    DWORD now = GetTickCount();
    if (h->dd != (void *)I32(0x4af684) || now - h->seen > 400) {       /* neu auf dem Schirm: passt das Portraet noch? */
        int w, hh; DWORD *p = sprite_px(portrait, &w, &hh), k = p ? hash_px(p, w * hh) : 0;
        free(p);
        if (h->dd != (void *)I32(0x4af684) || k != h->hash || h->back.tw == 0 || h->H != (int)((2 * HUD_R + 2 * HUD_M) * UI_H / 100.0f)) {
            DWORD t = GetTickCount();
            h->dd = (void *)I32(0x4af684); h->hash = k;
            h->tried = gdip() && hud_bake(h, enemy, portrait) ? 1 : -1;
            logf_("anzeige %d: %d, %dx%d in %lu ms", enemy, h->tried, h->W, h->H, GetTickCount() - t);
        }
        h->shown = h->late = -1;
    }
    h->seen = GetTickCount();
    return h->tried > 0;
}

static void hud_draw(int enemy, int value, int lives) {
    Hud *h = &g_hud[enemy];
    float u = UI_H / 100.0f, v = clampf(value / (float)FULL, 0, 1), t = (GetTickCount() & 0xFFFFFF) / 1000.0f;
    float x = enemy ? 1.0f * u : UI_W - h->W - 1.0f * u, y = UI_H - h->H - 1.0f * u;
    float span = HUD_L * u - 0.7f * u, x0, x1, pulse;
    if (h->shown < 0) h->shown = h->late = h->value = v;
    if (v < h->value - 0.001f) h->hit = GetTickCount() | 1;
    h->value = v;
    h->shown += (v - h->shown) * 0.35f;
    if (h->late < h->shown) h->late = h->shown;
    if (!h->hit || GetTickCount() - h->hit > 550) h->late += (h->shown - h->late) * 0.10f;
    pulse = v <= 0.26f ? wave(t * 7) : 0;                             /* wenig Energie: Balken blinkt rot */
    if (!enemy && lives >= 0) {
        WCHAR n[8]; float S = 5.2f * u, w, bx = x + h->W - (HUD_M + 1.9f) * u, by = y + h->H - (HUD_M + 2.4f) * u;
        wsprintfW(n, L"%d", lives);
        Img *im = text(n, S * 0.78f, T_NUM, &w);
        if (im) img_draw(im, bx - im->w / 2.0f, by - im->h / 2.0f - 0.05f * u, im->w, im->h, 0xFFFFFFFF);
        img_draw(&h->badge, bx - h->badge.w / 2.0f, by - h->badge.h / 2.0f, h->badge.w, h->badge.h, 0xFFFFFFFF);
    }
    img_draw(&h->front, x, y, h->W, h->H, 0xFFFFFFFF);
    /* Aladdins Balken waechst vom Medaillon nach links, der des Gegners nach rechts */
    float root = enemy ? (HUD_M + 2 * HUD_R) * u : (HUD_M + HUD_L) * u, dir = enemy ? 1.0f : -1.0f, tip = root + dir * span * h->shown, tail = root + dir * span * h->late;
    float cy = y + h->H / 2.0f + 1.6f * u;
    if (h->shown > 0.004f) {
        float under = enemy ? -HUD_R * u : HUD_R * u, k;
        x0 = min(tip, root + under); x1 = max(tip, root + under);
        /* wandernder Glanz */
        k = fmodf(t * 0.28f, 1.6f);
        if (k < 1) {
            float gx = root + dir * span * h->shown * (1 - k), hw = 3.2f * u;
            float a = max(x0, gx - hw), b = min(x1, gx + hw);
            if (b > a) quad(&g_dot.mat[0], x + a, cy - 1.9f * u, x + b, cy + 1.9f * u, (a - gx + hw) / (2 * hw) * 64.0f / g_dot.tw, 0, (b - gx + hw) / (2 * hw) * 64.0f / g_dot.tw, 64.0f / g_dot.th, 0xFF707070, GLOW);
        }
        if (h->shown < 0.995f) quad(&g_dot.mat[0], x + tip - 1.1f * u, cy - 2.6f * u, x + tip + 1.1f * u, cy + 2.6f * u, 0, 0, 64.0f / g_dot.tw, 64.0f / g_dot.th, enemy ? 0xFFFFA060 : 0xFF90D8FF, GLOW);
        DWORD c = 0xFFFFFFFF;
        if (pulse > 0 && !enemy) c = 0xFF000000 | 255 << 16 | (int)(mixf(255, 90, pulse)) << 8 | (int)(mixf(255, 90, pulse));
        img_slice(&h->fill, x, y, x0, x1, c, BLEND);
    }
    if (fabsf(tail - tip) > 0.5f) img_slice(&h->trail, x, y, min(tip, tail), max(tip, tail), 0xFFFFFFFF, BLEND);
    img_draw(&h->back, x, y, h->W, h->H, 0xFFFFFFFF);
    if (pulse > 0 && !enemy) quad(&g_dot.mat[0], x - 4 * u, y - 4 * u, x + h->W + 4 * u, y + h->H + 4 * u, 0, 0, 64.0f / g_dot.tw, 64.0f / g_dot.th, 0xFF000000 | (int)(150 * pulse) << 16 | (int)(20 * pulse) << 8, GLOW);
}

/* ---- einzelne Bildchen (Aepfel) scharf ---- */
static struct { int no; DWORD hash, seen; void *dd; Img im; float w, h; } g_small[12];
static int small_get(int no) {
    DWORD now = GetTickCount();
    int i, s = 0, w, h, j;
    for (i = 0; i < 12; i++) {
        if (g_small[i].no == no) { s = i; break; }
        if (g_small[i].seen < g_small[s].seen) s = i;
    }
    if (g_small[s].no != no || g_small[s].dd != (void *)I32(0x4af684) || now - g_small[s].seen > 400) {
        DWORD *p = sprite_px(no, &w, &h), k = p ? hash_px(p, w * h) : 0;
        if (!p) return -1;
        if (g_small[s].no != no || g_small[s].hash != k || g_small[s].dd != (void *)I32(0x4af684)) {
            DWORD *big = calloc((w + 4) * (h + 4), 4), *hd;     /* etwas Rand, sonst sind die Umrisse beschnitten */
            for (j = 0; j < h; j++) memcpy(big + (j + 2) * (w + 4) + 2, p + j * w, w * 4);
            hd = make_toon(big, w + 4, h + 4);
            i = img_make(&g_small[s].im, hd, (w + 4) * HD, (h + 4) * HD);
            free(big); free(hd);
            g_small[s].no = i ? no : 0; g_small[s].hash = k; g_small[s].dd = (void *)I32(0x4af684); g_small[s].w = w; g_small[s].h = h;
            if (!i) { free(p); return -1; }
        }
        free(p);
    }
    g_small[s].seen = now;
    return s;
}
static int small_draw(int no, float x, float y) {
    int s = small_get(no);
    float sx = UI_W / 512.0f, sy = UI_H / 240.0f;
    if (s < 0) return 0;
    img_draw(&g_small[s].im, (x - 2) * sx, (y - 2) * sy, (g_small[s].w + 4) * sx, (g_small[s].h + 4) * sy, 0xFFFFFFFF);
    return 1;
}

typedef void (__cdecl *spr_fn)(int, int, int, int, int, int);
typedef void (__cdecl *part_fn)(int, int, int, int, int, int, int);
static spr_fn real_spr;
static part_fn real_part;
static void __cdecl hookSpr(int x, int y, int no, int bright, int mode, int scale) {
    DWORD ret = (DWORD)__builtin_return_address(0);
    if (ret > 0x42c4c0 && ret < 0x42c910) {
        if (ret == 0x42c910) ;
        else if (ret <= 0x42c6b6) {
            if (hud_ready(&g_hud[0], 0, 0x39)) {
                if (ret == 0x42c6b6) hud_draw(0, I32(0x4b25b8), I32(0x4b25b4) >> 12);       /* der Rahmen kommt zuletzt */
                return;
            }
        } else if (ret <= 0x42c869) {
            if (hud_ready(&g_hud[1], 1, 0x49)) {
                if (ret == 0x42c869) hud_draw(1, I32(0x4b25c0), -1);
                return;
            }
        }
    }
    if (ret == 0x42c910 && small_draw(no, (float)x, (float)y)) return;
    real_spr(x, y, no, bright, mode, scale);
}
static void __cdecl hookPart(int x, int y, int no, int bright, int mode, int side, int cut) {
    DWORD ret = (DWORD)__builtin_return_address(0);
    if (ret > 0x42c4c0 && ret <= 0x42c6b6 && g_hud[0].tried > 0) return;
    if (ret > 0x42c6b6 && ret < 0x42c869 && g_hud[1].tried > 0) return;
    real_part(x, y, no, bright, mode, side, cut);
}

static void hud_init(void) {
    static const BYTE sprOld[10] = {0x8B, 0x44, 0x24, 0x10, 0x81, 0xEC, 0xE4, 0, 0, 0};
    static const BYTE partOld[6] = {0x81, 0xEC, 0xE4, 0, 0, 0};
    real_spr = (spr_fn)detour(0x438040, sprOld, sizeof sprOld, (void *)hookSpr);
    if (real_spr) real_part = (part_fn)detour(0x438d50, partOld, sizeof partOld, (void *)hookPart);
    if (!real_part) logf_("anzeige: unbekannte Aladdin.exe");
}
