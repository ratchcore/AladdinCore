/* Groessere Sichtweite. Das Original zeichnet nur etwa 5 Kacheln weit und blendet ganze
   Levelzonen aus; dahinter sieht man das Himmelsbild. */
#define FAR_SCALE 4
typedef void (__cdecl *sky_fn)(int);
static sky_fn real_sky;
static cam_fn real_zone;
static int g_shown[512], g_nshown;   /* nur fuers Zeichnen eingeblendete Objekte */
static int g_far = 1;

/* Himmel und Nebel eines Levels werden gesetzt: Grenzen weiter hinausschieben */
static void __cdecl hookSky(int a) {
    static const int adr[4] = {0x4b4618, 0x4b4610, 0x4b4624, 0x4b4628};
    int i;
    real_sky(a);
    if (!g_far || I32(0x4b4640) <= 1) return;   /* Modus 1: Lichtkreis um Aladdin, gehoert zum Level */
    for (i = 0; i < 4; i++) if (I32(adr[i]) > 0 && I32(adr[i]) < 0x40000) I32(adr[i]) = I32(adr[i]) * FAR_SCALE;
}

/* Nach jedem Schritt: das Spiel waehlt die sichtbaren Zonen. Zum Zeichnen alle freigeben. */
static void __cdecl hookZone(void) {
    int s, n = 0;
    real_zone();
    g_nshown = 0;
    if (!g_far || I32(0x4b1e28) != 4 || I32(0x4b4640) <= 1) return;
    I32(0x4b242c) = -1;
    for (s = I32(0x6226b0); s && n < 4000; s = I32(s + 4), n++)
        if (!(I32(s + 0xec) & 0x40000) && !(I32(s + 0xe8) & 4) && g_nshown < 512) {
            I32(s + 0xec) |= 0x40000;
            g_shown[g_nshown++] = s;
        }
}

/* Vor dem naechsten Schritt zuruecknehmen, damit ferne Gegner weiter schlafen */
static void far_restore(void) {
    while (g_nshown > 0) I32(g_shown[--g_nshown] + 0xec) &= ~0x40000;
}

static void far_init(void) {
    static const BYTE skyOld[5] = {0xA1, 0x04, 0x02, 0x4B, 0x00};
    static const BYTE zoneOld[6] = {0x8B, 0x0D, 0x48, 0x7A, 0x4A, 0x00};
    if (GetEnvironmentVariableA("ALADDINFIX_NOFAR", NULL, 0)) g_far = 0;
    real_sky = (sky_fn)detour(0x41e1d0, skyOld, sizeof skyOld, (void *)hookSky);
    real_zone = (cam_fn)detour(0x41e030, zoneOld, sizeof zoneOld, (void *)hookZone);
}
