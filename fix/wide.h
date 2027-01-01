/* Breitbild (Hor+): das Spiel rechnet fest mit 4:3. Wir weiten den horizontalen
   Blickwinkel passend zur eingestellten Aufloesung, die Bildhoehe bleibt gleich.
   Adressen gelten fuer Aladdin.exe vom 24.10.2000; bei anderen Bytes passiert nichts. */
static float g_tanScale = 1.0f;

static double reg_number(const char *name) {
    char buf[64] = {0};
    DWORD cb = sizeof buf - 1, type = 0;
    if (RegGetValueA(HKEY_CURRENT_USER, OUR_KEY "\\Disney Interactive\\Aladdin\\1.0", name,
                     RRF_RT_REG_SZ | RRF_RT_REG_DWORD, &type, buf, &cb)) return 0;
    return type == REG_DWORD ? (double)*(DWORD *)buf : atof(buf);
}

static int poke(DWORD addr, const void *expect, const void *repl, size_t n) {
    void *p = (void *)addr;
    DWORD old;
    if (memcmp(p, expect, n)) return 0;
    VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy(p, repl, n);
    VirtualProtect(p, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, n);
    return 1;
}

/* Ersatz fuer "fstp dword ptr [0x4aa7d0]" (tan des halben Blickwinkels) */
__attribute__((naked)) static void tanStub(void) {
    __asm__ volatile("fmuls %0\n\t" "fstps 0x4aa7d0\n\t" "ret" : : "m"(g_tanScale));
}

static void widescreen(void) {
    double w = reg_number("ScreenW"), h = reg_number("ScreenH");
    if (w <= 0 || h <= 0 || w / h < 1.34) return;

    static const BYTE tanOld[6] = {0xD9, 0x1D, 0xD0, 0xA7, 0x4A, 0x00};
    BYTE call[6] = {0xE8, 0, 0, 0, 0, 0x90};
    *(LONG *)(call + 1) = (LONG)((DWORD)tanStub - (0x4028e1 + 5));

    float invOld = 0.75f, invNew = (float)(h / w);
    float aspOld = 4.0f / 3.0f, aspNew = (float)(w / h);
    g_tanScale = (float)((w / h) / (4.0 / 3.0));

    if (memcmp((void *)0x4028e1, tanOld, 6) || memcmp((void *)0x4115d9, &invOld, 4)) {
        logf_("widescreen: unbekannte Aladdin.exe, nichts geaendert");
        return;
    }
    poke(0x4028e1, tanOld, call, 6);
    poke(0x4115d9, &invOld, &invNew, 4);
    poke(0x49da20, &aspOld, &aspNew, 4);
    logf_("widescreen: %.0fx%.0f", w, h);
}
