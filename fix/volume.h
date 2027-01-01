/* Nur fuer Testlaeufe (ALADDINFIX_VOLUME=20): Lautstaerke allein dieses Prozesses setzen */
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
static const GUID IID_Meter = {0xC02216F6, 0x8C67, 0x4B5B, {0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64}};
static void *g_meter;
static void test_volume(void) {
    char v[8] = {0};
    IMMDeviceEnumerator *en = NULL; IMMDevice *dev = NULL;
    IAudioSessionManager *mgr = NULL; ISimpleAudioVolume *vol = NULL;
    float level = 0;
    if (!GetEnvironmentVariableA("ALADDINFIX_VOLUME", v, sizeof v)) return;
    CoInitialize(NULL);
    if (SUCCEEDED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator, (void **)&en)) &&
        SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eRender, eConsole, &dev)) &&
        SUCCEEDED(IMMDevice_Activate(dev, &IID_IAudioSessionManager, CLSCTX_ALL, NULL, (void **)&mgr)) &&
        SUCCEEDED(IAudioSessionManager_GetSimpleAudioVolume(mgr, NULL, FALSE, &vol))) {
        ISimpleAudioVolume_SetMasterVolume(vol, atoi(v) / 100.0f, NULL);
        ISimpleAudioVolume_GetMasterVolume(vol, &level);
        ISimpleAudioVolume_QueryInterface(vol, &IID_Meter, &g_meter);
        logf_("lautstaerke %.0f%%", level * 100);
    } else logf_("lautstaerke: nicht gesetzt");
}

/* Kommt gerade Ton aus dem Spiel? Hoechster Pegel je Sekunde, nur bei Testlaeufen */
static void test_peak(void) {
    static float top; static DWORD at;
    float v = 0;
    if (!g_meter) return;
    (*(HRESULT (WINAPI ***)(void *, float *))g_meter)[3](g_meter, &v);
    if (v > top) top = v;
    if (GetTickCount() - at > 1000) { at = GetTickCount(); { DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid); logf_("pegel %d/1000 vorn %d", (int)(top * 1000), pid == GetCurrentProcessId()); } top = 0; }
}
