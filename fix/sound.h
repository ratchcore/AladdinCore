/* Ton im Hintergrund weiterspielen: DirectSound schaltet Puffer ohne GLOBALFOCUS beim Raustabben stumm */
#include <mmsystem.h>
#include <dsound.h>
typedef HRESULT (WINAPI *sbuf_fn)(void *, DSBUFFERDESC *, void **, void *);
static sbuf_fn real_sbuf;
static HRESULT WINAPI hookSoundBuffer(void *ds, DSBUFFERDESC *d, void **out, void *outer) {
    DWORD old = d ? d->dwFlags : 0;
    HRESULT hr;
    if (!d || (old & DSBCAPS_PRIMARYBUFFER)) return real_sbuf(ds, d, out, outer);
    d->dwFlags = (old & ~DSBCAPS_STICKYFOCUS) | DSBCAPS_GLOBALFOCUS;
    hr = real_sbuf(ds, d, out, outer);
    d->dwFlags = old;
    if (FAILED(hr)) hr = real_sbuf(ds, d, out, outer);
    return hr;
}

static void sound_init(void) {
    HRESULT (WINAPI *create)(void *, void **, void *);
    IUnknown *ds = NULL;
    HMODULE m = LoadLibraryA("dsound.dll");
    if (real_sbuf || !m || !(create = (void *)GetProcAddress(m, "DirectSoundCreate"))) return;
    if (FAILED(create(NULL, (void **)&ds, NULL)) || !ds) return;
    void **vt = *(void ***)ds;
    real_sbuf = (sbuf_fn)vt[3];
    swap_slot(&vt[3], (void *)hookSoundBuffer);
    ds->lpVtbl->Release(ds);
    logf_("ton: laeuft im Hintergrund weiter");
}
