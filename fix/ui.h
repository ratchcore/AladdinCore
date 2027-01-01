/* Scharfe Oberflaeche: HD-Fassungen der Schrift- und Bildtexturen und ein eigener Startbildschirm.
   Alles entsteht beim Start aus den Dateien des installierten Spiels. */
#include <ddraw.h>

typedef struct { int type, w, h; void *surf, *tex, *pal, *raw, *sys; } Mat;      /* 0x4adf8c[], 0x20 Bytes */
typedef struct { float x, y, z, rhw; DWORD color, spec; float u, v; } Vtx;
typedef struct Poly { struct Poly *next; Vtx *v; int n; void *idx; int nidx; Mat *mat, *mat2; int flags; } Poly;
#define UI_LIST (*(Poly **)0x524ec0)      /* zuletzt gezeichnete Ebene; neuere Eintraege liegen weiter hinten */
#define COM(obj, slot, type) ((type)(*(void ***)(obj))[slot])

typedef HRESULT (WINAPI *lock_fn)(void *, RECT *, DDSURFACEDESC2 *, DWORD, HANDLE);
typedef HRESULT (WINAPI *unlock_fn)(void *, RECT *);

static DWORD scale8(DWORD v, DWORD mask) {
    int sh = 0; DWORD m = mask;
    if (!m) return 255;
    while (!(m & 1)) { m >>= 1; sh++; }
    return ((v & mask) >> sh) * 255 / m;
}

/* Textur des Spiels als ARGB lesen */
static DWORD *read_tex(Mat *m, int *w, int *h) {
    DDSURFACEDESC2 d;
    PALETTEENTRY pal[256];
    DWORD *out;
    int x, y;
    memset(&d, 0, sizeof d); d.dwSize = sizeof d;
    if (!m->surf || COM(m->surf, 25, lock_fn)(m->surf, NULL, &d, DDLOCK_WAIT | DDLOCK_READONLY, NULL)) return NULL;
    *w = d.dwWidth; *h = d.dwHeight;
    int bits = d.ddpfPixelFormat.dwRGBBitCount;
    if (g_debug) logf_("tex %dx%d bits %d flags %lx masken %lx %lx %lx %lx typ %x", *w, *h, bits, d.ddpfPixelFormat.dwFlags,
        d.ddpfPixelFormat.dwRBitMask, d.ddpfPixelFormat.dwGBitMask, d.ddpfPixelFormat.dwBBitMask, d.ddpfPixelFormat.dwRGBAlphaBitMask, m->type);
    memset(pal, 0, sizeof pal);
    if (bits == 8 && m->pal) COM(m->pal, 4, HRESULT (WINAPI *)(void *, DWORD, DWORD, DWORD, PALETTEENTRY *))(m->pal, 0, 0, 256, pal);
    out = malloc(*w * *h * 4);
    for (y = 0; y < *h; y++) for (x = 0; x < *w; x++) {
        BYTE *p = (BYTE *)d.lpSurface + y * d.lPitch + x * bits / 8;
        DWORD v = bits == 32 ? *(DWORD *)p : bits == 16 ? *(WORD *)p : *p;
        if (bits == 8) out[y * *w + x] = (DWORD)pal[v].peFlags << 24 | pal[v].peRed << 16 | pal[v].peGreen << 8 | pal[v].peBlue;
        else out[y * *w + x] = scale8(v, (d.ddpfPixelFormat.dwFlags & 1) ? d.ddpfPixelFormat.dwRGBAlphaBitMask : 0) << 24
            | scale8(v, d.ddpfPixelFormat.dwRBitMask) << 16 | scale8(v, d.ddpfPixelFormat.dwGBitMask) << 8 | scale8(v, d.ddpfPixelFormat.dwBBitMask);
    }
    COM(m->surf, 32, unlock_fn)(m->surf, NULL);
    return out;
}


/* ---- Hochrechnen ----
   Alte Texturen haben harte Ein-Pixel-Kanten. Deckung weich interpolieren und wieder scharf
   schwellen ergibt glatte Umrisse, die Farbe wird getrennt davon weich interpoliert. */
#define HD 6
static float g_soft = 0.95f;
static void kernel(int smooth, float k[HD][6]) {
    int i, j;
    for (i = 0; i < HD; i++) {
        float t = (i + 0.5f) / HD - 0.5f, sum = 0;
        for (j = 0; j < 6; j++) {
            float x = fabsf(j - 2 - t), v;
            if (smooth) v = expf(-x * x / (2 * g_soft * g_soft));
            else v = x < 1 ? (1.5f * x - 2.5f) * x * x + 1 : x < 2 ? ((-0.5f * x + 2.5f) * x - 4) * x + 2 : 0;
            k[i][j] = v; sum += v;
        }
        for (j = 0; j < 6; j++) k[i][j] /= sum;
    }
}

static float *enlarge(const float *src, int w, int h, int smooth) {
    float k[HD][6], *tmp = malloc(sizeof(float) * w * HD * h), *out = malloc(sizeof(float) * w * HD * h * HD);
    int x, y, j;
    kernel(smooth, k);
    for (y = 0; y < h; y++) for (x = 0; x < w * HD; x++) {
        int c = x / HD; const float *q = k[x % HD]; float v = 0;
        for (j = 0; j < 6; j++) { int p = c + j - 2; v += q[j] * src[y * w + (p < 0 ? 0 : p >= w ? w - 1 : p)]; }
        tmp[y * w * HD + x] = v;
    }
    for (y = 0; y < h * HD; y++) {
        int c = y / HD; const float *q = k[y % HD]; float *o = out + y * w * HD;
        memset(o, 0, sizeof(float) * w * HD);
        for (j = 0; j < 6; j++) {
            int p = c + j - 2; const float *r = tmp + (p < 0 ? 0 : p >= h ? h - 1 : p) * w * HD;
            for (x = 0; x < w * HD; x++) o[x] += q[j] * r[x];
        }
    }
    free(tmp);
    return out;
}

/* Farben gueltiger Pixel nach aussen ziehen, sonst entstehen dunkle Saeume */
static void spread(DWORD *col, BYTE *set, int w, int h, int times) {
    int n = w * h, x, y, dx, dy;
    BYTE *next = malloc(n);
    while (times--) {
        memcpy(next, set, n);
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) if (!set[y * w + x]) {
            int r = 0, g = 0, b = 0, k = 0;
            for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++) {
                int X = x + dx, Y = y + dy;
                if (X < 0 || Y < 0 || X >= w || Y >= h || !set[Y * w + X]) continue;
                DWORD q = col[Y * w + X]; r += q >> 16 & 255; g += q >> 8 & 255; b += q & 255; k++;
            }
            if (k) { col[y * w + x] = (r / k) << 16 | (g / k) << 8 | b / k; next[y * w + x] = 1; }
        }
        memcpy(set, next, n);
    }
    free(next);
}

static float edge(float v, float mid) {
    v = (v - mid) * (HD * 1.1f) + 0.5f;
    return v < 0 ? 0 : v > 1 ? 1 : v;
}

/* outline: Schrift und Logo haben eine schwarze Kontur. Koerper und Kontur getrennt glaetten. */
static DWORD *make_hd(const DWORD *in, int w, int h, int outline) {
    int n = w * h, N = n * HD * HD, i, c;
    float *f = malloc(sizeof(float) * n), *all = NULL, *body = NULL, *rgb[3];
    DWORD *out = malloc(N * 4), *col = malloc(n * 4);
    BYTE *set = malloc(n);
    memcpy(col, in, n * 4);
    for (i = 0; i < n; i++) f[i] = (in[i] >> 24) / 255.0f;
    if (!outline) all = enlarge(f, w, h, 1);
    for (i = 0; i < n; i++) {
        DWORD q = in[i];
        set[i] = (q >> 24) > 127 && (!outline || (q >> 16 & 255) + (q >> 8 & 255) + (q & 255) > 120);
        f[i] = set[i];
    }
    if (outline) {
        float keep = g_soft, *fine;
        body = enlarge(f, w, h, 1);
        g_soft = 0.68f; fine = enlarge(f, w, h, 1);            /* kleine Schrift oben im Logo */
        memcpy(body, fine, sizeof(float) * w * HD * 38 * HD); free(fine);
        g_soft = 1.15f; all = enlarge(f, w, h, 1); g_soft = keep;
    }
    spread(col, set, w, h, 4);
    for (c = 0; c < 3; c++) {
        for (i = 0; i < n; i++) f[i] = (float)(col[i] >> (16 - c * 8) & 255);
        rgb[c] = enlarge(f, w, h, outline);
    }
    for (i = 0; i < N; i++) {
        float k = body ? edge(body[i], 0.47f) : 1;
        DWORD v = (DWORD)(edge(all[i], outline ? 0.16f : 0.47f) * 255) << 24;
        for (c = 0; c < 3; c++) {
            float x = rgb[c][i] * k;
            v |= (DWORD)(x < 0 ? 0 : x > 255 ? 255 : x) << (16 - c * 8);
        }
        out[i] = v;
    }
    for (c = 0; c < 3; c++) free(rgb[c]);
    free(all); free(body); free(f); free(col); free(set);
    return out;
}

/* ---- GDI+ (flache C-Schnittstelle) ---- */
typedef struct { float x, y, w, h; } RectG;
typedef struct { UINT ver; void *cb; BOOL a, b; } GpIn;
#define GP(ret, name, args) ret __stdcall name args
GP(int, GdiplusStartup, (ULONG_PTR *, const GpIn *, void *));
GP(int, GdipCreateBitmapFromFile, (const WCHAR *, void **));
GP(int, GdipCreateBitmapFromScan0, (int, int, int, int, BYTE *, void **));
GP(int, GdipGetImageGraphicsContext, (void *, void **));
GP(int, GdipGetImageWidth, (void *, UINT *));
GP(int, GdipGetImageHeight, (void *, UINT *));
GP(int, GdipDisposeImage, (void *));
GP(int, GdipDeleteGraphics, (void *));
GP(int, GdipSetSmoothingMode, (void *, int));
GP(int, GdipSetInterpolationMode, (void *, int));
GP(int, GdipSetPixelOffsetMode, (void *, int));
GP(int, GdipDrawImageRectRect, (void *, void *, float, float, float, float, float, float, float, float, int, void *, void *, void *));
GP(int, GdipCreatePath, (int, void **));
GP(int, GdipDeletePath, (void *));
GP(int, GdipAddPathString, (void *, const WCHAR *, int, void *, int, float, const RectG *, void *));
GP(int, GdipGetPathWorldBounds, (void *, RectG *, void *, void *));
GP(int, GdipCreateFontFamilyFromName, (const WCHAR *, void *, void **));
GP(int, GdipStringFormatGetGenericTypographic, (void **));
GP(int, GdipCreateSolidFill, (DWORD, void **));
GP(int, GdipCreateLineBrushFromRect, (const RectG *, DWORD, DWORD, int, int, void **));
GP(int, GdipDeleteBrush, (void *));
GP(int, GdipFillPath, (void *, void *, void *));
GP(int, GdipFillRectangle, (void *, void *, float, float, float, float));
GP(int, GdipCreatePen1, (DWORD, float, int, void **));
GP(int, GdipSetPenLineJoin, (void *, int));
GP(int, GdipDrawPath, (void *, void *, void *));
GP(int, GdipDeletePen, (void *));
#define ARGB32 0x26200A

static void *g_family, *g_typo;
static int gdip(void) {
    static int state;
    if (!state) {
        ULONG_PTR token; GpIn in = {1, NULL, FALSE, FALSE};
        state = GdiplusStartup(&token, &in, NULL) ? -1 : 1;
        if (state > 0 && GdipCreateFontFamilyFromName(L"Palatino Linotype", NULL, &g_family)
                      && GdipCreateFontFamilyFromName(L"Georgia", NULL, &g_family)) state = -1;
        if (state > 0) GdipStringFormatGetGenericTypographic(&g_typo);
    }
    return state > 0;
}

/* Zeichenflaeche im Speicher */
typedef struct { DWORD *px; int w, h; void *bmp, *g; } Canvas;
static int canvas(Canvas *c, int w, int h) {
    c->w = w; c->h = h; c->px = calloc(w * h, 4);
    if (!c->px || GdipCreateBitmapFromScan0(w, h, w * 4, ARGB32, (BYTE *)c->px, &c->bmp)) return 0;
    GdipGetImageGraphicsContext(c->bmp, &c->g);
    GdipSetSmoothingMode(c->g, 4); GdipSetInterpolationMode(c->g, 7); GdipSetPixelOffsetMode(c->g, 4);
    return 1;
}
static void canvas_close(Canvas *c) { GdipDeleteGraphics(c->g); GdipDisposeImage(c->bmp); free(c->px); }

/* ---- Eigene Texturen ---- */
#define UI_W I32(0x4afd2c)
#define UI_H I32(0x4afd30)
#define TILE 1024
#define PREMUL (*(BYTE *)0x6084d7)
typedef struct { int w, h, nx, ny, tw, th; Mat *mat; } Img;      /* tw, th: Groesse einer Kachel im Speicher */

static int upload(Mat *m, const DWORD *px, int pitch, int w, int h, int tw, int th) {
    DDSURFACEDESC2 d;
    int x, y;
    memset(m, 0, sizeof *m); memset(&d, 0, sizeof d);
    d.dwSize = sizeof d; d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
    d.dwWidth = tw; d.dwHeight = th;
    d.ddsCaps.dwCaps = DDSCAPS_TEXTURE; d.ddsCaps.dwCaps2 = DDSCAPS2_TEXTUREMANAGE;
    d.ddpfPixelFormat.dwSize = sizeof d.ddpfPixelFormat; d.ddpfPixelFormat.dwFlags = DDPF_RGB | DDPF_ALPHAPIXELS;
    d.ddpfPixelFormat.dwRGBBitCount = 32; d.ddpfPixelFormat.dwRBitMask = 0xFF0000; d.ddpfPixelFormat.dwGBitMask = 0xFF00;
    d.ddpfPixelFormat.dwBBitMask = 0xFF; d.ddpfPixelFormat.dwRGBAlphaBitMask = 0xFF000000;
    void *dd = (void *)I32(0x4af684);
    HRESULT hr = COM(dd, 6, HRESULT (WINAPI *)(void *, DDSURFACEDESC2 *, void **, void *))(dd, &d, &m->surf, NULL);
    if (hr) { logf_("textur %dx%d: %lx", tw, th, hr); return 0; }
    memset(&d, 0, sizeof d); d.dwSize = sizeof d;
    if (COM(m->surf, 25, lock_fn)(m->surf, NULL, &d, DDLOCK_WAIT | DDLOCK_WRITEONLY, NULL)) return 0;
    for (y = 0; y < th; y++) {
        DWORD *to = (DWORD *)((BYTE *)d.lpSurface + y * d.lPitch);
        memset(to, 0, tw * 4);
        if (y < h) for (x = 0; x < w; x++) {      /* das Spiel mischt mit vormultiplizierter Deckung */
            DWORD q = px[y * pitch + x], k = PREMUL ? q >> 24 : 255, a = q >> 24;
            to[x] = a << 24 | (q >> 16 & 255) * k / 255 << 16 | (q >> 8 & 255) * k / 255 << 8 | (q & 255) * k / 255;
        }
    }
    COM(m->surf, 32, unlock_fn)(m->surf, NULL);
    return !COM(m->surf, 0, HRESULT (WINAPI *)(void *, const void *, void **))(m->surf, (void *)0x49ddc0, &m->tex);
}

static void img_free(Img *im) {
    int i;
    for (i = 0; im->mat && i < im->nx * im->ny; i++) {
        if (im->mat[i].tex) COM(im->mat[i].tex, 2, ULONG (WINAPI *)(void *))(im->mat[i].tex);
        if (im->mat[i].surf) COM(im->mat[i].surf, 2, ULONG (WINAPI *)(void *))(im->mat[i].surf);
    }
    free(im->mat); memset(im, 0, sizeof *im);
}

static int img_make(Img *im, const DWORD *px, int w, int h) {
    int i, j, step = TILE - 1;      /* Kacheln teilen sich eine Pixelreihe, damit keine Naht entsteht */
    img_free(im);
    im->w = w; im->h = h; im->nx = (w - 2) / step + 1; im->ny = (h - 2) / step + 1;
    im->tw = im->th = TILE;
    if (im->nx * im->ny == 1) { while (im->tw / 2 >= w) im->tw /= 2; while (im->th / 2 >= h) im->th /= 2; }
    im->mat = calloc(im->nx * im->ny, sizeof(Mat));
    for (j = 0; j < im->ny; j++) for (i = 0; i < im->nx; i++) {
        int tw = min(TILE, w - i * step), th = min(TILE, h - j * step);
        if (!upload(&im->mat[j * im->nx + i], px + j * step * w + i * step, w, tw, th, im->tw, im->th)) { img_free(im); return 0; }
    }
    return 1;
}

#define QUADS 900
static struct { Poly p; Vtx v[4]; } g_quads[QUADS];
static int g_nquads;
#define BLEND 0xD06b      /* ohne Bit 4, das nimmt nur den Blauanteil der Farbe (MONOENABLE); Deckung = Textur x Farbe; 0x10 waere der harte Alphatest des Originals */
#define GLOW  0xb06b

static void quad(Mat *m, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, DWORD color, int flags) {
    if (g_nquads >= QUADS) return;
    Poly *p = &g_quads[g_nquads].p; Vtx *v = g_quads[g_nquads++].v;
    int i;
    for (i = 0; i < 4; i++) {
        int right = i == 1 || i == 2, low = i >= 2;
        v[i].x = right ? x1 : x0; v[i].y = low ? y1 : y0; v[i].z = 0; v[i].rhw = 1;
        v[i].u = right ? u1 : u0; v[i].v = low ? v1 : v0; v[i].color = color; v[i].spec = 0;
    }
    p->v = v; p->n = 4; p->idx = NULL; p->nidx = 0; p->mat = m; p->mat2 = NULL; p->flags = flags;
    p->next = UI_LIST; UI_LIST = p;
}

static void img_draw(Img *im, float x, float y, float w, float h, DWORD color) {
    int i, j, step = TILE - 1;
    float sx = w / im->w, sy = h / im->h;
    for (j = 0; j < im->ny && im->mat; j++) for (i = 0; i < im->nx; i++) {
        /* von Pixelmitte zu Pixelmitte der gemeinsamen Reihe */
        int px = i * step, py = j * step, pw = min(TILE, im->w - px), ph = min(TILE, im->h - py);
        float l = px ? 0.5f : 0, t = py ? 0.5f : 0, r = px + pw < im->w ? pw - 0.5f : pw, b = py + ph < im->h ? ph - 0.5f : ph;
        quad(&im->mat[j * im->nx + i], x + (px + l) * sx - 0.5f, y + (py + t) * sy - 0.5f, x + (px + r) * sx - 0.5f, y + (py + b) * sy - 0.5f,
             l / im->tw, t / im->th, r / im->tw, b / im->th, color, BLEND);
    }
}

/* ---- Schrift ----
   Jeder Buchstabe des Spiels wird durch eine Vektorschrift in Bildschirmaufloesung ersetzt. */
#define ATLAS 2048
typedef struct { short x, y, w, h; float ox, oy, adv; } Glyph;   /* Lage im Atlas; Abstand zum Schreibursprung; Laufweite */
static Glyph g_glyph[256];
static Mat g_atlas;
static short g_char_of[4096];                /* Bildnummer -> Zeichen */
static struct { WORD spr, yoff, w, h; } g_font_old[256], *g_font;
static float g_em;

/* Das Spiel hat eine eigene Zeichenbelegung. Akzente stehen hinter dem Buchstaben ("Zuru$ck"). */
static int is_accent(int c) { return c == '$' || c == '&' || c == '^' || c == '+' || c == '~'; }
static WCHAR shape(int c) {
    static const struct { BYTE c; WCHAR w; } own[] = {
        {'$', 0xA8}, {'&', 0xB4}, {'^', 0x2C6}, {'+', 0x60}, {'~', 0x2DC}, {'(', 0xC7}, {')', 0xBF}, {'*', 0xB0}, {'{', 0xA1},
        {'}', 0xDF}, {0xA1, '['}, {0xA6, '*'}, {0xA7, 0xA7}, {0xA9, '&'}, {0xAA, 0xAA}, {0xAB, 0xAB}, {0xAC, '+'}, {0xB2, 0xB2},
        {0xB5, 0xB5}, {0xBB, '$'}, {0xBC, '('}, {0xBD, 0xBD}, {0xBE, ')'}, {0xBF, ']'}, {0xC6, 0xC6}, {0xC7, 0xC7}, {0xD8, 0xD8},
        {0xDF, '{'}, {0xE0, 0x153}, {0xE1, 0x152}, {0xE6, 0xE6}, {0xE7, '\\'}, {0xEC, 0xEC}, {0xED, 0xED}, {0xEE, 0xEE},
        {0xEF, 0xEF}, {0xF7, '}'}, {0xF8, 0xF8}, {0xFE, '<'}};
    int i;
    for (i = 0; i < (int)(sizeof own / sizeof *own); i++) if (own[i].c == c) return own[i].w;
    if (c <= 32 || c > 126 || strchr("<>[]`", c)) return 0;      /* Tastensymbole und Unbekanntes bleiben wie sie sind */
    return c;
}

/* Farbverlauf der Originalschrift abschauen: im Startmenue golden, sonst weiss */
static void font_colors(DWORD *top, DWORD *bottom) {
    struct { WORD fl; signed char mat, x; float u0, u1, v0, v1; } *s;
    int w, h, y, x, half, c, sum[2][3] = {{0}}, n[2] = {0};
    s = (void *)(I32(0x4adf94) + 20 * g_font['E'].spr);
    Mat *m = &(*(Mat **)0x4adf8c)[s->mat];
    DWORD *px = read_tex(m, &w, &h);
    *top = 0xFFFFFFFF; *bottom = 0xFFFFFFFF;
    if (!px) return;
    int y0 = (int)(s->v0 * h), y1 = (int)(s->v1 * h), x0 = (int)(s->u0 * w), x1 = (int)(s->u1 * w);
    for (y = max(0, y0); y < y1 && y < h; y++) for (x = max(0, x0); x < x1 && x < w; x++) {
        DWORD q = px[y * w + x];
        if (!(q >> 24) || (q >> 16 & 255) < 90) continue;
        half = y > (y0 + y1) / 2; n[half]++;
        for (c = 0; c < 3; c++) sum[half][c] += q >> (16 - 8 * c) & 255;
    }
    free(px);
    for (half = 0; half < 2; half++) if (n[half]) {
        DWORD v = 0xFF;
        int white = sum[half][2] / n[half] > 190;
        for (c = 0; c < 3; c++) v = v << 8 | (white ? 255 : min(255, sum[half][c] / n[half] * 11 / 10));
        *(half ? bottom : top) = v;
    }
}

static int font_build(void) {
    Canvas cv;
    DWORD top, bottom;
    int c, x = 2, y = 2, row = 0;
    float line = UI_H / 240.0f, out;                  /* eine Spielzeile in Pixeln */
    HDC dc = CreateCompatibleDC(NULL);
    HFONT f = CreateFontW(-1000, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 0, 0, L"Palatino Linotype"), old = SelectObject(dc, f);
    if (!gdip() || !canvas(&cv, ATLAS, ATLAS)) return 0;
    g_em = 21.5f * line * g_font['E'].h / 17;          /* Grossbuchstaben so hoch wie im Original */
    out = 1.0f * line;
    font_colors(&top, &bottom);
    memset(g_glyph, 0, sizeof g_glyph);
    for (c = 33; c < 256; c++) {
        WCHAR s[2] = {shape(c), 0};
        void *p, *b, *pen; RectG at = {0, 0, 0, 0}, r;
        int adv = 0;
        if (!s[0]) continue;
        GetCharWidth32W(dc, s[0], s[0], &adv);
        GdipCreatePath(0, &p);
        GdipAddPathString(p, s, 1, g_family, 1, g_em, &at, g_typo);
        GdipGetPathWorldBounds(p, &r, NULL, NULL);
        int gw = (int)(r.w + 2 * out + 4), gh = (int)(r.h + 2 * out + 4);
        if (r.w < 0.5f) { GdipDeletePath(p); continue; }
        if (x + gw > ATLAS - 2) { x = 2; y += row + 2; row = 0; }
        if (y + gh > ATLAS - 2) { GdipDeletePath(p); logf_("schrift: atlas voll"); break; }
        GdipDeletePath(p); GdipCreatePath(0, &p);
        at.x = x + out + 2 - r.x; at.y = y + out + 2 - r.y;
        GdipAddPathString(p, s, 1, g_family, 1, g_em, &at, g_typo);
        GdipCreatePen1(0xFF000000, 2 * out, 2, &pen); GdipSetPenLineJoin(pen, 2);
        GdipDrawPath(cv.g, pen, p); GdipDeletePen(pen);
        RectG lr = {0, at.y + 0.25f * g_em, 8, 0.75f * g_em};
        GdipCreateLineBrushFromRect(&lr, top, bottom, 1, 3, &b);
        GdipFillPath(cv.g, b, p); GdipDeleteBrush(b); GdipDeletePath(p);
        g_glyph[c] = (Glyph){x, y, gw, gh, r.x - out - 2, r.y - out - 2, adv * g_em / 1000};
        x += gw + 2; row = max(row, gh);
    }
    SelectObject(dc, old); DeleteObject(f); DeleteDC(dc);
    if (g_atlas.tex) COM(g_atlas.tex, 2, ULONG (WINAPI *)(void *))(g_atlas.tex);
    if (g_atlas.surf) COM(g_atlas.surf, 2, ULONG (WINAPI *)(void *))(g_atlas.surf);
    c = upload(&g_atlas, cv.px, ATLAS, ATLAS, ATLAS, ATLAS, ATLAS);
    canvas_close(&cv);
    return c;
}

static float ascent(void) {      /* Oberkante der Zeile bis Grundlinie, GDI+ legt den Text oben an */
    static float a;
    if (!a) {
        void *p; RectG at = {0, 0, 0, 0}, r;
        GdipCreatePath(0, &p); GdipAddPathString(p, L"H", 1, g_family, 1, 1000, &at, g_typo);
        GdipGetPathWorldBounds(p, &r, NULL, NULL); GdipDeletePath(p);
        a = (r.y + r.h) / 1000;
    }
    return a;
}

/* Tabelle des Spiels: Breiten anpassen, damit Zentrieren und Umbrechen weiter stimmen */
static int font_ready(void) {
    static int bad, w, h; static void *dd;
    int c;
    void *t = (void *)I32(0x622ec0);
    if (bad || !t || !I32(0x4adf94) || !I32(0x4adf8c)) return 0;
    if (t == (void *)g_font && !memcmp(t, g_font_old, sizeof g_font_old) && w == UI_W && h == UI_H && dd == (void *)I32(0x4af684)) return 1;
    g_font = t; w = UI_W; h = UI_H; dd = (void *)I32(0x4af684);
    if (g_font['E'].spr >= 4096 || !g_font['E'].w || !font_build()) { bad = 1; return 0; }
    memset(g_char_of, 0, sizeof g_char_of);
    for (c = 33; c < 256; c++) {
        if (!g_glyph[c].w || !g_font[c].w || g_font[c].spr >= 4096) { g_glyph[c].w = 0; continue; }
        g_char_of[g_font[c].spr] = c;
        if (!is_accent(c)) g_font[c].w = (WORD)(g_glyph[c].adv * 512 / UI_W + 1.0f);
    }
    memcpy(g_font_old, t, sizeof g_font_old);
    logf_("schrift: %dx%d em %d, E %d hoch", w, h, (int)g_em, g_font['E'].h);
    return 1;
}

static DWORD g_back_tick;      /* zuletzt eigener Hintergrund in den Optionen */
typedef void (__cdecl *glyph_fn)(int, int, int, int, int, DWORD, int, int, int);
static glyph_fn real_glyph;
static void __cdecl hookGlyph(int spr, int x, int y, int w, int h, DWORD color, int a, int b, int d) {
    static int last;
    static float base, mid;      /* Grundlinie und Mitte des letzten Buchstabens, fuer den Akzent darueber */
    Poly *old = UI_LIST, *p;
    int c = spr > 0 && spr < 4096 && font_ready() ? g_char_of[spr] : 0;
    real_glyph(spr, x, y, w, h, color, a, b, d);
    if (!c) return;
    Glyph *g = &g_glyph[c];
    float sx = UI_W / 512.0f, sy = UI_H / 240.0f, kx, ky, x0, y0;
    ky = (float)h / g_font[c].h;
    if (is_accent(c)) {
        kx = ky;
        x0 = mid - g->w * kx / 2;
        y0 = base + (g->oy - ascent() * g_em - (last >= 'a' ? 0 : 0.2f * g_em)) * ky;
    } else {
        kx = (float)w / g_font[c].w;
        x0 = x * sx + (w * sx - g->adv * kx) / 2 + g->ox * kx;
        base = (y + (g_font[c].yoff - 1) * ky) * sy;
        mid = (x + w / 2.0f) * sx;
        y0 = base + (g->oy - ascent() * g_em) * ky;
        last = c;
    }
    for (p = UI_LIST; p && p != old; p = p->next) {
        int i;
        p->mat = &g_atlas; p->flags &= ~0x10;
        for (i = 0; i < 4; i++) {
            int right = i == 1 || i == 2, low = i >= 2;
            if (GetTickCount() - g_back_tick < 200) {      /* nicht gewaehlte Eintraege waeren sonst zu dunkel */
                DWORD q = p->v[i].color;
                p->v[i].color = (q & 0xFF000000) | min(255, (q >> 16 & 255) * 17 / 10) << 16 | min(255, (q >> 8 & 255) * 17 / 10) << 8 | min(255, (q & 255) * 17 / 10);
            }
            p->v[i].x = x0 + (right ? g->w * kx : 0) - 0.5f; p->v[i].y = y0 + (low ? g->h * ky : 0) - 0.5f;
            p->v[i].u = (g->x + (right ? g->w : 0)) / (float)ATLAS; p->v[i].v = (g->y + (low ? g->h : 0)) / (float)ATLAS;
        }
    }
}

/* ---- Startbildschirm ---- */
static Img g_bg, g_logo, g_item[3][2], g_dot;
static int g_title_state;      /* 0 neu, 1 fertig, -1 geht nicht: Original zeigen */
static char g_title_text[3][64];

static const char *title_string(int i) {
    static const int t[3] = {0x4a8d64, 0x4a8d68, 0x4a8d90};
    return (const char *)I32(t[i] + 4 * I32(0x4b2604));
}

static void widen(const char *s, WCHAR *o) {
    static const char base[] = "aouAOU"; static const WCHAR two[] = {0xE4, 0xF6, 0xFC, 0xC4, 0xD6, 0xDC};
    static const struct { char c; WCHAR w; } comb[] = {{'$', 0x308}, {'&', 0x301}, {'^', 0x302}, {'+', 0x300}, {'~', 0x303}};
    int n = 0, i;
    for (; *s && n < 62; s++) {
        const char *k = *s == '$' && n && o[n - 1] < 128 ? strchr(base, (char)o[n - 1]) : NULL;
        if (k) { o[n - 1] = two[k - base]; continue; }
        for (i = 0; i < 5 && comb[i].c != *s; i++) ;
        if (i < 5) { WCHAR in[3] = {n ? o[n - 1] : ' ', comb[i].w, 0}, out[8];
            if (n && FoldStringW(MAP_PRECOMPOSED, in, 2, out, 8) == 1) o[n - 1] = out[0];
            continue; }
        o[n++] = *s == ' ' || !shape((BYTE)*s) ? (BYTE)*s : shape((BYTE)*s);
    }
    o[n] = 0;
}

static int bake_item(int i, float size) {
    WCHAR s[64]; RectG at = {0, 0, 0, 0}, r; void *p, *b, *pen; Canvas c; int sel;
    float m = size * 0.35f;
    widen(title_string(i), s);
    GdipCreatePath(0, &p); GdipAddPathString(p, s, -1, g_family, 1, size, &at, g_typo);
    GdipGetPathWorldBounds(p, &r, NULL, NULL); GdipDeletePath(p);
    at.x = m - r.x; at.y = m;
    GdipCreatePath(0, &p); GdipAddPathString(p, s, -1, g_family, 1, size, &at, g_typo);
    for (sel = 0; sel < 2; sel++) {
        if (!canvas(&c, (int)(r.w + 2 * m), (int)(size * 1.4f + 2 * m))) return 0;
        int k;      /* weicher Schatten oder Leuchten aus uebereinander gelegten Strichen */
        for (k = 6; k > 0; k--) {
            GdipCreatePen1((sel ? 0x0EFFA028 : 0x18100418), k * size * 0.055f, 2, &pen); GdipSetPenLineJoin(pen, 2);
            GdipDrawPath(c.g, pen, p); GdipDeletePen(pen);
        }
        GdipCreatePen1(0xC0180820, size * 0.06f, 2, &pen); GdipSetPenLineJoin(pen, 2);
        GdipDrawPath(c.g, pen, p); GdipDeletePen(pen);
        RectG lr = {0, at.y + size * 0.3f, 8, size * 0.8f};
        GdipCreateLineBrushFromRect(&lr, sel ? 0xFFFFF3C4 : 0xFFF6EAD8, sel ? 0xFFF7A823 : 0xFFD9C3AE, 1, 3, &b);
        GdipFillPath(c.g, b, p); GdipDeleteBrush(b);
        k = img_make(&g_item[i][sel], c.px, c.w, c.h);
        canvas_close(&c);
        if (!k) return 0;
    }
    GdipDeletePath(p);
    return 1;
}

#include "backdrop.h"

static int bake_bg(void) {
    void *src = NULL, *b; UINT w, h; Canvas c; int ok;
    float W = UI_W * 1.04f, H = UI_H * 1.04f, k;
    if (!canvas(&c, (int)W, (int)H)) return 0;
    if (GdipCreateBitmapFromFile(L"start.png", &src)) {
        paint_dunes(c.px, c.w, c.h);
        ok = img_make(&g_bg, c.px, c.w, c.h);
        canvas_close(&c);
        return ok;
    }
    GdipGetImageWidth(src, &w); GdipGetImageHeight(src, &h);
    k = max(W / w, H / h);
    GdipDrawImageRectRect(c.g, src, (W - w * k) / 2, H - h * k, w * k, h * k, 0, 0, w, h, 2, NULL, NULL, NULL);
    GdipDisposeImage(src);
    /* Abendstimmung: oben kuehl, unten warm, links dunkel fuer das Menue */
    RectG all = {-1, -1, W + 2, H + 2}, left = {-1, -1, W * 0.68f, H + 2}, low = {-1, H * 0.72f, W + 2, H * 0.28f + 2};
    GdipCreateLineBrushFromRect(&all, 0x70301058, 0x28FF7A10, 1, 3, &b);
    GdipFillRectangle(c.g, b, 0, 0, W, H); GdipDeleteBrush(b);
    GdipCreateLineBrushFromRect(&left, 0xE6140620, 0x00140620, 0, 3, &b);
    GdipFillRectangle(c.g, b, 0, 0, W * 0.68f - 2, H); GdipDeleteBrush(b);
    GdipCreateLineBrushFromRect(&low, 0x00100418, 0xB0100418, 1, 3, &b);
    GdipFillRectangle(c.g, b, 0, H * 0.72f + 1, W, H); GdipDeleteBrush(b);
    ok = img_make(&g_bg, c.px, c.w, c.h);
    canvas_close(&c);
    return ok;
}

/* Logo aus den vier Teilen des Originals zusammensetzen und hochrechnen */
static int bake_logo(Poly *first, Poly *end) {
    struct { Mat *m; float x, y, u0, v0, u1, v1; } part[4];
    int n = 0, i, x, y, w, h, ok;
    float mx = 1e9f, my = 1e9f, sx = UI_W / 512.0f, sy = UI_H / 240.0f;
    Poly *p;
    for (p = first; p && p != end; p = p->next)
        if (p->n == 4 && p->mat && p->v[2].x - p->v[0].x > 0.35f * UI_W && p->v[2].y - p->v[0].y < 0.4f * UI_H && (p->flags & 0xFFFF) == 0x907f) {
            if (n == 4) return 0;
            part[n].m = p->mat; part[n].x = p->v[0].x / sx; part[n].y = p->v[0].y / sy;
            part[n].u0 = p->v[0].u; part[n].v0 = p->v[0].v; part[n].u1 = p->v[2].u; part[n].v1 = p->v[2].v;
            mx = min(mx, part[n].x); my = min(my, part[n].y); n++;
        }
    if (n != 4) return 0;
    enum { LW = 444, LH = 140 };
    DWORD *raw = calloc(LW * LH, 4);
    for (i = 0; i < 4; i++) {
        DWORD *t = read_tex(part[i].m, &w, &h);
        int ox = (int)(part[i].x - mx + 6.5f), oy = (int)(part[i].y - my + 6.5f);
        int u0 = (int)(part[i].u0 * w), u1 = (int)(part[i].u1 * w + 0.99f), v0 = (int)(part[i].v0 * h), v1 = (int)(part[i].v1 * h + 0.99f);
        if (!t) continue;
        for (y = v0; y < v1; y++) for (x = u0; x < u1; x++)
            if (ox + x - u0 < LW && oy + y - v0 < LH && (t[y * w + x] >> 24)) raw[(oy + y - v0) * LW + ox + x - u0] = t[y * w + x];
        free(t);
    }
    g_soft = 1.0f;
    DWORD *big = make_hd(raw, LW, LH, 1);
    g_soft = 0.95f;
    free(raw);
    Canvas c; void *src;
    int W = (int)(UI_H * 0.80f), H = (int)(W * LH / (LW * 0.625f));
    if (!canvas(&c, W, H)) return 0;
    GdipCreateBitmapFromScan0(LW * HD, LH * HD, LW * HD * 4, ARGB32, (BYTE *)big, &src);
    GdipDrawImageRectRect(c.g, src, 0, 0, W, H, 0, 0, LW * HD, LH * HD, 2, NULL, NULL, NULL);
    GdipDisposeImage(src); free(big);
    ok = img_make(&g_logo, c.px, W, H);
    canvas_close(&c);
    return ok;
}

static int bake_dot(void) {
    DWORD px[64 * 64]; int x, y;
    for (y = 0; y < 64; y++) for (x = 0; x < 64; x++) {
        float d = sqrtf((x - 31.5f) * (x - 31.5f) + (y - 31.5f) * (y - 31.5f)) / 31.5f, v = d < 1 ? (1 - d) * (1 - d) : 0;
        int k = (int)(v * 255);
        px[y * 64 + x] = 0xFF000000 | k << 16 | k << 8 | k;
    }
    return img_make(&g_dot, px, 64, 64);
}

static float wave(float a) { return sinf(a) * 0.5f + 0.5f; }
static DWORD shade(float a) { a = a < 0 ? 0 : a > 1 ? 1 : a; return PREMUL ? (DWORD)(a * 255) * 0x01010101 : (DWORD)(a * 255) << 24 | 0xFFFFFF; }
static DWORD gold(float a) { int k = (int)(a * 255); return 0xFF000000 | k << 16 | (k * 170 / 255) << 8 | k * 70 / 255; }

static void draw_dust(float t) {
    float W = (float)UI_W, H = (float)UI_H;
    int i;
    for (i = 0; i < 46; i++) {      /* Staub im Abendlicht */
        float sp = 0.012f + 0.022f * wave(i * 7.3f), s = H * (0.004f + 0.010f * wave(i * 3.7f));
        float y = 1.05f - fmodf(t * sp + wave(i * 12.9f) * 1.1f, 1.1f), x = wave(i * 5.17f + 1) + 0.02f * sinf(t * 0.4f + i);
        float k = wave(t * (0.5f + 0.5f * wave(i * 2.1f)) + i) * 0.5f * min(1.0f, t / 2);
        quad(&g_dot.mat[0], x * W - s, y * H - s, x * W + s, y * H + s, 0, 0, 64.0f / g_dot.tw, 64.0f / g_dot.th, gold(k), GLOW);
    }
}

static void draw_title(void) {
    static float glow[3], px, py;
    static DWORD start, last;
    DWORD now = GetTickCount();
    int i, sel = I32(0x4b01fc), age = I32(0x4b020c) - I32(0x4b1e34);
    float W = (float)UI_W, H = (float)UI_H, t, in, tx = 0, ty = 0;
    if (!start || now - last > 1000) start = now;
    last = now;
    t = (now - start) / 1000.0f;
    in = (age - 0x60) / 40.0f; in = in < 0 ? 0 : in > 1 ? 1 : in;      /* das Menue nimmt ab 0x88 Eingaben an */
    HWND hw = game_window(); POINT p; RECT r;
    if (hw && GetForegroundWindow() == hw && GetCursorPos(&p) && ScreenToClient(hw, &p) && GetClientRect(hw, &r) && PtInRect(&r, p)) {
        tx = p.x / (float)r.right - 0.5f; ty = p.y / (float)r.bottom - 0.5f;
    }
    px += (tx - px) * 0.06f; py += (ty - py) * 0.06f;

    for (i = 0; i < 3; i++) {
        float x = H * 0.115f, y = (160 + 25 * i - 6) / 240.0f * H, on = i == sel;
        glow[i] += (on - glow[i]) * 0.28f;
        Img *a = &g_item[i][0], *b = &g_item[i][1];
        float slide = glow[i] * H * 0.022f - (1 - in) * H * 0.05f;
        if (!a->mat || !b->mat) continue;
        img_draw(b, x + slide, y - b->h / 2.0f, b->w, b->h, shade(glow[i] * in));
        img_draw(a, x + slide, y - a->h / 2.0f, a->w, a->h, shade((1 - glow[i]) * 0.80f * in));
    }
    draw_dust(t);
    if (g_logo.mat) img_draw(&g_logo, H * 0.075f, H * 0.07f, g_logo.w, g_logo.h, shade(in));
    img_draw(&g_bg, -0.02f * W - px * 0.026f * W, -0.02f * H - py * 0.026f * H, g_bg.w, g_bg.h, 0xFFFFFFFF);
}

/* Hintergrund der Optionen: dasselbe Bild, abgedunkelt */
static void (__cdecl *real_back)(void);
static int g_in_title;
static void __cdecl hookBack(void) {
    if (g_in_title || g_title_state != 1) { real_back(); return; }
    draw_dust(100 + (GetTickCount() & 0xFFFFFF) / 1000.0f);
    img_draw(&g_bg, -0.02f * UI_W, -0.02f * UI_H, g_bg.w, g_bg.h, 0xFF4E4058);
    g_back_tick = GetTickCount();
}

static void (__cdecl *real_title)(void);
static void __cdecl hookTitle(void) {
    static void *dd; static int w, h;
    int i;
    Poly *old = UI_LIST;
    g_in_title = 1; real_title(); g_in_title = 0;
    if (dd != (void *)I32(0x4af684) || w != UI_W || h != UI_H) {     /* andere Aufloesung: neu backen */
        dd = (void *)I32(0x4af684); w = UI_W; h = UI_H; g_title_state = 0;
        img_free(&g_logo);
    }
    if (InterlockedExchange(&g_shot_done, 0) && g_title_state > 0) g_title_state = 0;
    if (!g_title_state) {
        DWORD t = GetTickCount();
        g_title_state = gdip() && bake_bg() && bake_dot() ? 1 : -1;
        for (i = 0; i < 3; i++) g_title_text[i][0] = 0;
        logf_("startbild: %d in %lu ms", g_title_state, GetTickCount() - t);
    }
    if (g_title_state < 0) return;
    for (i = 0; i < 3; i++) if (strncmp(g_title_text[i], title_string(i), 63)) {
        strncpy(g_title_text[i], title_string(i), 63);
        if (!bake_item(i, UI_H * 0.066f)) { g_title_state = -1; return; }
    }
    if (!g_logo.mat && UI_LIST != old) bake_logo(UI_LIST, old);
    if (!g_logo.mat && I32(0x4b020c) - I32(0x4b1e34) > 0x120) { logf_("startbild: kein Logo gefunden"); g_title_state = -1; return; }
    UI_LIST = old;
    draw_title();
}

#include "hud.h"
#include "save.h"
#include "pause.h"

/* Nur fuer die Fehlersuche: cmd.txt mit "dump name" (Texturen und Zeichenliste) oder "poke adresse wert" (hex) */
static void debug_command(void) {
    static int tick; FILE *f; char line[200], name[64], path[128]; unsigned a, v; int i, w, h;
    if (++tick % 5 || !(f = fopen("cmd.txt", "r"))) return;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "poke %x %x", &a, &v) == 2) { I32(a) = v; logf_("poke %x = %x", a, v); }
        else if (sscanf(line, "sprite %x", &a) == 1) {
            DWORD *px = sprite_px(a, &w, &h);
            if (px) { snprintf(path, sizeof path, "spr_%02x_%dx%d.raw", a, w, h); FILE *o = fopen(path, "wb"); fwrite(px, 4, w * h, o); fclose(o); free(px); }
        }
        else if (sscanf(line, "dump %60s", name) == 1) {
            FILE *o; Poly *p; Mat *mats = *(Mat **)0x4adf8c;
            CreateDirectoryA(name, NULL);
            snprintf(path, sizeof path, "%s\\liste.txt", name); o = fopen(path, "w");
            for (p = UI_LIST; p && o; p = p->next) fprintf(o, "n%d mat %d m2 %d fl %x  %.1f,%.1f %.1f,%.1f uv %.4f,%.4f %.4f,%.4f c %lx\n", p->n, p->mat ? (int)(p->mat - mats) : -1,
                p->mat2 ? (int)(p->mat2 - mats) : -1, p->flags, p->v[0].x, p->v[0].y, p->v[p->n - 2].x, p->v[p->n - 2].y, p->v[0].u, p->v[0].v, p->v[p->n - 2].u, p->v[p->n - 2].v, p->v[0].color);
            if (o) fclose(o);
            snprintf(path, sizeof path, "%s\\sprites.bin", name); o = fopen(path, "wb"); fwrite((void *)I32(0x4adf94), 20, 1200, o); fclose(o);
            snprintf(path, sizeof path, "%s\\index.bin", name); o = fopen(path, "wb"); fwrite((void *)0x52fda0, 4, 1, o); fclose(o);
            for (i = 0; i < I32(0x4adf90) && i < 400; i++) {
                DWORD *px = mats[i].surf ? read_tex(&mats[i], &w, &h) : NULL;
                if (!px) continue;
                snprintf(path, sizeof path, "%s\\t%03d_%dx%d.raw", name, i, w, h); o = fopen(path, "wb"); fwrite(px, 4, w * h, o); fclose(o); free(px);
            }
            logf_("dump %s: %d texturen", name, I32(0x4adf90));
        }
    }
    fclose(f); DeleteFileA("cmd.txt");
}

static void (__cdecl *real_flush)(void);
static void __cdecl hookFlush(void) {
    if (g_debug) debug_command();
    if (g_photo) UI_LIST = NULL;
    if (g_want_scene) {      /* erst die Szene fertig zeichnen, dann fuer den Pausenhintergrund abgreifen */
        Poly *ui = UI_LIST;
        g_want_scene = 0;
        UI_LIST = NULL; real_flush(); scene_grab(); UI_LIST = ui;
    }
    if (shot_wanted()) { Poly *ui = UI_LIST; UI_LIST = NULL; real_flush(); shot_take(); UI_LIST = ui; }
    real_flush();
    g_nquads = 0;
}

/* Nur fuer die Fehlersuche: Absturzstelle festhalten */
static LONG CALLBACK crash_note(EXCEPTION_POINTERS *e) {
    static int n; DWORD i, *sp = (DWORD *)e->ContextRecord->Esp;
    if (e->ExceptionRecord->ExceptionCode == 0xC0000005 && n++ < 3) {
        HMODULE me = GetModuleHandleA("aal.dll");
        logf_("absturz bei %p (aal %p) adresse %lx", e->ExceptionRecord->ExceptionAddress, me, (long)e->ExceptionRecord->ExceptionInformation[1]);
        for (i = 0; i < 160; i++) if ((sp[i] > 0x401000 && sp[i] < 0x49d000) || (sp[i] - (DWORD)me < 0x40000)) logf_("  stapel +%lx: %lx (aal+%lx)", i * 4, sp[i], sp[i] - (DWORD)me);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void ui_init(void) {
    static const BYTE flushOld[5] = {0x83, 0xEC, 0x44, 0x53, 0x55};
    static const BYTE titleOld[7] = {0x53, 0x56, 0xBE, 0x80, 0x00, 0x00, 0x00};
    static const BYTE backOld[6] = {0x53, 0x55, 0x56, 0x57, 0x33, 0xFF};
    static const BYTE glyphOld[7] = {0x8B, 0x44, 0x24, 0x04, 0x83, 0xEC, 0x08};
    if (GetEnvironmentVariableA("ALADDINFIX_NOUI", NULL, 0)) return;
    if (g_debug) AddVectoredExceptionHandler(1, crash_note);
    real_flush = (void (__cdecl *)(void))detour(0x427020, flushOld, sizeof flushOld, (void *)hookFlush);
    real_title = (void (__cdecl *)(void))detour(0x415f50, titleOld, sizeof titleOld, (void *)hookTitle);
    if (real_title) real_glyph = (glyph_fn)detour(0x448a80, glyphOld, sizeof glyphOld, (void *)hookGlyph);
    if (real_glyph) real_back = (void (__cdecl *)(void))detour(0x415e90, backOld, sizeof backOld, (void *)hookBack);
    if (real_back && real_flush) hud_init(), save_init(), pause_init();
    if (!real_glyph) logf_("startbild: unbekannte Aladdin.exe");
}
