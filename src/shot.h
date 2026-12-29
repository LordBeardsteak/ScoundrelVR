// Small automatic pictures of what each eye gets, next to the log. At most 60 per session: after every change of view, then every 45 seconds.
#pragma once
#include <wincodec.h>
static std::atomic<int> g_shots{1}; static std::atomic<int64_t> g_shotSoon{0};
struct Slot; static void shotTry(Slot &k);
static void saveJpg(const wchar_t *path, UINT w, UINT h, std::vector<uint8_t> &bgr) {
    IWICImagingFactory *f = nullptr; IWICStream *s = nullptr; IWICBitmapEncoder *e = nullptr; IWICBitmapFrameEncode *r = nullptr; GUID pf = GUID_WICPixelFormat24bppBGR; HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f));
    if (SUCCEEDED(hr)) hr = f->CreateStream(&s); if (SUCCEEDED(hr)) hr = s->InitializeFromFilename(path, GENERIC_WRITE); if (SUCCEEDED(hr)) hr = f->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &e); if (SUCCEEDED(hr)) hr = e->Initialize(s, WICBitmapEncoderNoCache); if (SUCCEEDED(hr)) hr = e->CreateNewFrame(&r, nullptr);
    if (SUCCEEDED(hr)) hr = r->Initialize(nullptr); if (SUCCEEDED(hr)) hr = r->SetSize(w, h); if (SUCCEEDED(hr)) hr = r->SetPixelFormat(&pf); if (SUCCEEDED(hr)) hr = r->WritePixels(h, w * 3, (UINT)bgr.size(), bgr.data()); if (SUCCEEDED(hr)) hr = r->Commit(); if (SUCCEEDED(hr)) hr = e->Commit();
    if (FAILED(hr)) { static int n; if (n++ < 3) logf_("Picture not saved: 0x%lx", hr); } if (r) r->Release(); if (e) e->Release(); if (s) s->Release(); if (f) f->Release();
}
