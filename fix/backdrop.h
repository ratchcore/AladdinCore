/* Hintergrund des Startbildschirms. Es wird kein Bild mitgeliefert: Zuerst steht dort eine gerechnete
   Wuestennacht. Sobald im eigenen Spiel zum ersten Mal gespielt wird, entsteht daraus eine Aufnahme
   (start.png neben der Aladdin.exe), die ab dann gezeigt wird. Loeschen genuegt, um eine neue zu machen. */
GP(int, GdipSaveImageToFile, (void *, const WCHAR *, const CLSID *, const void *));

static float noise1(float x) { float i = floorf(x), f = x - i, a = sinf(i * 127.1f) * 43758.547f, b = sinf((i + 1) * 127.1f) * 43758.547f;
    a -= floorf(a); b -= floorf(b); f = f * f * (3 - 2 * f); return a + (b - a) * f; }
static float ridge(int k, float x) {      /* Hoehe der drei Duenenketten, 0 oben, 1 unten */
    static const float base[3] = {0.66f, 0.76f, 0.88f}, size[3] = {0.055f, 0.075f, 0.07f};
    return base[k] + size[k] * (sinf(x * (2.1f + k) + k * 2.3f + 0.6f) + 0.45f * sinf(x * (4.7f + k) + k * 1.1f));
}
static void paint_dunes(DWORD *px, int W, int H) {
    static const float col[3][3] = {{0.36f, 0.17f, 0.33f}, {0.52f, 0.25f, 0.24f}, {0.30f, 0.12f, 0.17f}};
    int x, y, k, c, i;
    for (x = 0; x < W; x++) {
        float u = (float)x / H, top[3], lit[3];      /* in Bildhoehen, damit nichts verzerrt */
        for (k = 0; k < 3; k++) { top[k] = ridge(k, u); lit[k] = min(1.0f, max(0.0f, 0.5f + (ridge(k, u + 0.01f) - top[k]) * 40)); }
        for (y = 0; y < H; y++) {
            float v = (float)y / H, t = min(1.0f, v / 0.72f), o[3];
            float mx = u - 1.34f, my = v - 0.22f, d = sqrtf(mx * mx + my * my), halo = expf(-d * 5);
            o[0] = 0.07f + 0.80f * t * t * t + 0.22f * halo; o[1] = 0.05f + 0.36f * t * t * t + 0.18f * halo; o[2] = 0.20f + 0.16f * t + 0.12f * halo;
            float cx = mx + 0.032f, cy = my + 0.018f, moon = min(1.0f, max(0.0f, (0.072f - d) * H)) * min(1.0f, max(0.0f, (sqrtf(cx * cx + cy * cy) - 0.064f) * H));
            o[0] += (1.00f - o[0]) * moon; o[1] += (0.92f - o[1]) * moon; o[2] += (0.72f - o[2]) * moon;
            for (k = 0; k < 3; k++) {
                float in = min(1.0f, max(0.0f, (v - top[k]) * H)), depth = expf(-(v - top[k]) * 7);
                float grain = 0.94f + 0.06f * noise1(v * 210 + 9 * sinf(u * 5 + k)), l = (0.55f + 0.75f * lit[k] * depth) * grain;
                if (in > 0) for (c = 0; c < 3; c++) o[c] += (col[k][c] * l - o[c]) * in;
            }
            DWORD p = 0xFF;
            for (c = 0; c < 3; c++) p = p << 8 | (DWORD)(min(1.0f, max(0.0f, o[c])) * 255);
            px[y * W + x] = p;
        }
    }
    for (i = 0; i < 260; i++) {      /* Sterne */
        float a = noise1(i * 3.0f + 1), b = noise1(i * 5.0f + 2), s = 0.25f + 0.75f * noise1(i * 7.0f + 3), r = H / 1440.0f * (0.8f + 1.5f * s);
        int X = (int)(a * W), Y = (int)(b * b * 0.58f * H), R = (int)r + 1, dx, dy;
        if (fabsf((float)X / H - 1.34f) < 0.09f && fabsf((float)Y / H - 0.22f) < 0.09f) continue;
        for (dy = -R; dy <= R; dy++) for (dx = -R; dx <= R; dx++) {
            float k2 = s * (1 - b * 0.6f) * min(1.0f, max(0.0f, r + 0.5f - sqrtf((float)(dx * dx + dy * dy))));
            if (X + dx < 0 || X + dx >= W || Y + dy < 0 || Y + dy >= H || k2 <= 0) continue;
            DWORD q = px[(Y + dy) * W + X + dx], n = 0xFF;
            for (c = 16; c >= 0; c -= 8) { float v = (float)(q >> c & 255); n = n << 8 | (DWORD)(v + (250 - v) * k2); }
            px[(Y + dy) * W + X + dx] = n;
        }
    }
}

/* ---- Aufnahme aus dem eigenen Spiel ---- */
static struct { DWORD *px; int w, h; } g_shot;
static volatile LONG g_shot_done;      /* 1: gespeichert, Startbild neu aufbauen */
static DWORD WINAPI shot_save(void *arg) {
    static const CLSID png = {0x557CF406, 0x1A04, 0x11D3, {0x9A, 0x73, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E}};
    void *bmp; int ok = 0;
    if (!GdipCreateBitmapFromScan0(g_shot.w, g_shot.h, g_shot.w * 4, ARGB32, (BYTE *)g_shot.px, &bmp)) {
        ok = !GdipSaveImageToFile(bmp, L"start.tmp", &png, NULL);
        GdipDisposeImage(bmp);
    }
    free(g_shot.px); g_shot.px = NULL;
    if (ok && MoveFileA("start.tmp", "start.png")) InterlockedExchange(&g_shot_done, 1); else DeleteFileA("start.tmp");
    return 0;
}
/* Ruhig stehender Aladdin, keine Szene: nach gut zwei Sekunden darf aufgenommen werden */
static int shot_wanted(void) {
    static int state, calm;
    if (!state) state = GetFileAttributesA("start.png") == INVALID_FILE_ATTRIBUTES ? 1 : -1;
    if (state < 0) return 0;
    calm = playing() && !I32(0x4b0200) && !I32(0x4ac6ec) && g_speed < 8 ? calm + 1 : 0;
    if (calm < 70) return 0;
    state = -1;
    return 1;
}
static void shot_take(void) {
    void *dev = (void *)I32(0x4af68c), *surf = (void *)I32(0x4af69c);
    DDSURFACEDESC2 d; int x, y, bits; typedef HRESULT (WINAPI *scene_fn)(void *);
    if (*(BYTE *)0x4afd99 || !dev || !surf || !gdip()) return;
    COM(dev, 10, scene_fn)(dev);
    memset(&d, 0, sizeof d); d.dwSize = sizeof d;
    if (!COM(surf, 25, lock_fn)(surf, NULL, &d, DDLOCK_WAIT | DDLOCK_READONLY, NULL)) {
        bits = d.ddpfPixelFormat.dwRGBBitCount;
        g_shot.w = d.dwWidth * 2 / 3; g_shot.h = d.dwHeight * 2 / 3;      /* Ausschnitt: Aladdin steht dann rechts neben dem Menue */
        int top = d.dwHeight * 23 / 100;
        g_shot.px = malloc(g_shot.w * g_shot.h * 4);
        for (y = 0; g_shot.px && y < g_shot.h; y++) for (x = 0; x < g_shot.w; x++) {
            BYTE *p = (BYTE *)d.lpSurface + (top + y) * d.lPitch + x * (bits / 8); DWORD v = bits == 16 ? *(WORD *)p : *(DWORD *)p;
            g_shot.px[y * g_shot.w + x] = 0xFF000000 | scale8(v, d.ddpfPixelFormat.dwRBitMask) << 16 | scale8(v, d.ddpfPixelFormat.dwGBitMask) << 8 | scale8(v, d.ddpfPixelFormat.dwBBitMask);
        }
        COM(surf, 32, unlock_fn)(surf, NULL);
    }
    COM(dev, 9, scene_fn)(dev);
    logf_("startbild: aufnahme %dx%d", g_shot.w, g_shot.h);
    if (g_shot.px) { HANDLE t = CreateThread(NULL, 0, shot_save, NULL, 0, NULL); if (t) CloseHandle(t); else { free(g_shot.px); g_shot.px = NULL; } }
}
