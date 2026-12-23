// Smart Viewer - video playback via the Windows Media Foundation Media Engine (frame-server mode).
// Frames are pulled into our own per-pixel-alpha windows, so videos behave like images:
// frameless, always on top, zoom/pan, full screen, board layout.
#include "common.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <evr.h>
#include <d3d11.h>
#include <d3d10.h>
#include <atomic>

#ifdef GetCurrentTime
#undef GetCurrentTime
#endif

// ---- Media Engine interfaces (layout per mfmediaengine.idl; not shipped with this MinGW) ----
static const GUID kCLSID_MFMediaEngineClassFactory = {0xb44392da, 0x499b, 0x446b, {0xa4, 0xcb, 0x00, 0x5f, 0xea, 0xd0, 0xe6, 0xd5}};
static const GUID kIID_IMFMediaEngineClassFactory = {0x4d645ace, 0x26aa, 0x4688, {0x9b, 0xe1, 0xdf, 0x35, 0x16, 0x99, 0x0b, 0x93}};
static const GUID kIID_IMFMediaEngineNotify = {0xfee7c112, 0xe776, 0x42b5, {0x9b, 0xbf, 0x00, 0x48, 0x52, 0x4e, 0x2b, 0xd5}};
static const GUID kMF_MEDIA_ENGINE_CALLBACK = {0xc60381b8, 0x83a4, 0x41f8, {0xa3, 0xd0, 0xde, 0x05, 0x07, 0x68, 0x49, 0xa9}};
static const GUID kMF_MEDIA_ENGINE_DXGI_MANAGER = {0x065702da, 0x1094, 0x486d, {0x86, 0x17, 0xee, 0x7c, 0xc4, 0xee, 0x46, 0x48}};
static const GUID kMF_MEDIA_ENGINE_VIDEO_OUTPUT_FORMAT = {0x5066893c, 0x8cf9, 0x42bc, {0x8b, 0x8a, 0x47, 0x22, 0x12, 0xe5, 0x27, 0x26}};

enum {
    MFME_EVENT_ERROR = 5,
    MFME_EVENT_LOADEDMETADATA = 10,
    MFME_EVENT_ENDED = 19,
    MFME_EVENT_FIRSTFRAMEREADY = 1009,
};

struct SVMediaEngine : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetError(IUnknown** error) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetErrorCode(int error) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetSourceElements(IUnknown* elements) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetSource(BSTR url) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentSource(BSTR* url) = 0;
    virtual USHORT STDMETHODCALLTYPE GetNetworkState() = 0;
    virtual int STDMETHODCALLTYPE GetPreload() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPreload(int preload) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetBuffered(IUnknown** buffered) = 0;
    virtual HRESULT STDMETHODCALLTYPE Load() = 0;
    virtual HRESULT STDMETHODCALLTYPE CanPlayType(BSTR type, int* answer) = 0;
    virtual USHORT STDMETHODCALLTYPE GetReadyState() = 0;
    virtual BOOL STDMETHODCALLTYPE IsSeeking() = 0;
    virtual double STDMETHODCALLTYPE GetCurrentTime() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetCurrentTime(double time) = 0;
    virtual double STDMETHODCALLTYPE GetStartTime() = 0;
    virtual double STDMETHODCALLTYPE GetDuration() = 0;
    virtual BOOL STDMETHODCALLTYPE IsPaused() = 0;
    virtual double STDMETHODCALLTYPE GetDefaultPlaybackRate() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultPlaybackRate(double rate) = 0;
    virtual double STDMETHODCALLTYPE GetPlaybackRate() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPlaybackRate(double rate) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPlayed(IUnknown** played) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSeekable(IUnknown** seekable) = 0;
    virtual BOOL STDMETHODCALLTYPE IsEnded() = 0;
    virtual BOOL STDMETHODCALLTYPE GetAutoPlay() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetAutoPlay(BOOL autoplay) = 0;
    virtual BOOL STDMETHODCALLTYPE GetLoop() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetLoop(BOOL loop) = 0;
    virtual HRESULT STDMETHODCALLTYPE Play() = 0;
    virtual HRESULT STDMETHODCALLTYPE Pause() = 0;
    virtual BOOL STDMETHODCALLTYPE GetMuted() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetMuted(BOOL muted) = 0;
    virtual double STDMETHODCALLTYPE GetVolume() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetVolume(double volume) = 0;
    virtual BOOL STDMETHODCALLTYPE HasVideo() = 0;
    virtual BOOL STDMETHODCALLTYPE HasAudio() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetNativeVideoSize(DWORD* cx, DWORD* cy) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetVideoAspectRatio(DWORD* cx, DWORD* cy) = 0;
    virtual HRESULT STDMETHODCALLTYPE Shutdown() = 0;
    virtual HRESULT STDMETHODCALLTYPE TransferVideoFrame(IUnknown* surface, const MFVideoNormalizedRect* src, const RECT* dst, const MFARGB* color) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnVideoStreamTick(LONGLONG* time) = 0;
};

struct SVMediaEngineClassFactory : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateInstance(DWORD flags, IMFAttributes* attributes, SVMediaEngine** engine) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateTimeRange(IUnknown** range) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateError(IUnknown** error) = 0;
};

struct SVMediaEngineNotify : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE EventNotify(DWORD event, DWORD_PTR param1, DWORD param2) = 0;
};

// ---- engine callback: runs on Media Foundation threads ----
class Notify : public SVMediaEngineNotify {
    LONG ref_ = 1;
public:
    HWND hwnd;
    UINT msg;
    HANDLE ready;  // set on metadata or error
    std::atomic<HRESULT> err{S_OK};
    std::atomic<bool> failed{false};
    Notify(HWND h, UINT m) : hwnd(h), msg(m) { ready = CreateEventW(nullptr, TRUE, FALSE, nullptr); }
    virtual ~Notify() { if (ready) CloseHandle(ready); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, kIID_IMFMediaEngineNotify)) {
            *ppv = static_cast<SVMediaEngineNotify*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&ref_); }
    ULONG STDMETHODCALLTYPE Release() override {
        LONG r = InterlockedDecrement(&ref_);
        if (r == 0) delete this;
        return (ULONG)r;
    }
    HRESULT STDMETHODCALLTYPE EventNotify(DWORD event, DWORD_PTR p1, DWORD p2) override {
        if (event == MFME_EVENT_ERROR) {
            failed = true;
            err = (HRESULT)p2;
            SetEvent(ready);
        } else if (event == MFME_EVENT_LOADEDMETADATA) {
            SetEvent(ready);
        }
        if (hwnd) PostMessageW(hwnd, msg, (WPARAM)event, (LPARAM)p1);
        return S_OK;
    }
};

// ---- shared D3D11 device (hardware decode + GPU scaling); falls back to WIC bitmaps ----
static int g_mfState = 0;  // 0 untried, 1 ok, -1 failed
static ID3D11Device* g_dev = nullptr;
static ID3D11DeviceContext* g_ctx = nullptr;
static IMFDXGIDeviceManager* g_dxgi = nullptr;
static SVMediaEngineClassFactory* g_factory = nullptr;

// mfplat.dll is loaded on demand: Windows N/KN editions without the Media Feature Pack lack it,
// and images must keep working there.
typedef HRESULT(WINAPI* MFStartupFn)(ULONG, DWORD);
typedef HRESULT(WINAPI* MFCreateAttributesFn)(IMFAttributes**, UINT32);
typedef HRESULT(WINAPI* MFCreateDXGIDeviceManagerFn)(UINT*, IMFDXGIDeviceManager**);
static MFCreateAttributesFn pMFCreateAttributes = nullptr;
static MFCreateDXGIDeviceManagerFn pMFCreateDXGIDeviceManager = nullptr;

static bool MediaInit() {
    if (g_mfState) return g_mfState > 0;
    g_mfState = -1;
    HMODULE mf = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!mf) return false;
    auto pMFStartup = (MFStartupFn)GetProcAddress(mf, "MFStartup");
    pMFCreateAttributes = (MFCreateAttributesFn)GetProcAddress(mf, "MFCreateAttributes");
    pMFCreateDXGIDeviceManager = (MFCreateDXGIDeviceManagerFn)GetProcAddress(mf, "MFCreateDXGIDeviceManager");
    if (!pMFStartup || !pMFCreateAttributes) return false;
    if (FAILED(pMFStartup(MF_VERSION, MFSTARTUP_FULL))) return false;
    if (FAILED(CoCreateInstance(kCLSID_MFMediaEngineClassFactory, nullptr, CLSCTX_INPROC_SERVER,
                                kIID_IMFMediaEngineClassFactory, (void**)&g_factory)))
        return false;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                        D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3};
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 5, D3D11_SDK_VERSION,
                                   &g_dev, nullptr, &g_ctx);
    if (FAILED(hr))
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels + 1, 4, D3D11_SDK_VERSION,
                               &g_dev, nullptr, &g_ctx);
    if (SUCCEEDED(hr)) {
        ID3D10Multithread* mt = nullptr;
        if (SUCCEEDED(g_dev->QueryInterface(__uuidof(ID3D10Multithread), (void**)&mt))) {
            mt->SetMultithreadProtected(TRUE);
            mt->Release();
        }
        UINT token = 0;
        if (!pMFCreateDXGIDeviceManager || FAILED(pMFCreateDXGIDeviceManager(&token, &g_dxgi)) || FAILED(g_dxgi->ResetDevice(g_dev, token))) {
            if (g_dxgi) { g_dxgi->Release(); g_dxgi = nullptr; }
        }
    }
    if (!g_dxgi) {  // software path: frames go to WIC bitmaps
        if (g_ctx) { g_ctx->Release(); g_ctx = nullptr; }
        if (g_dev) { g_dev->Release(); g_dev = nullptr; }
    }
    g_mfState = 1;
    return true;
}

struct Video {
    SVMediaEngine* eng = nullptr;
    Notify* cb = nullptr;
    int w = 0, h = 0;
    bool gotFrame = false;
    ID3D11Texture2D* rt = nullptr;
    ID3D11Texture2D* staging = nullptr;
    int tw = 0, th = 0;
    IWICBitmap* wic = nullptr;
    int ww = 0, wh = 0;
};

static const wchar_t* kVideoExts[] = {L".mp4", L".m4v", L".mov", L".wmv", L".avi"};

bool IsVideoExt(const std::wstring& path) {
    for (auto e : kVideoExts) if (HasExt(path, e)) return true;
    return false;
}

static void FreeTargets(Video* v) {
    if (v->rt) { v->rt->Release(); v->rt = nullptr; }
    if (v->staging) { v->staging->Release(); v->staging = nullptr; }
    if (v->wic) { v->wic->Release(); v->wic = nullptr; }
    v->tw = v->th = v->ww = v->wh = 0;
}

void VideoClose(Video* v) {
    if (!v) return;
    FreeTargets(v);
    if (v->cb) v->cb->hwnd = nullptr;
    if (v->eng) { v->eng->Shutdown(); v->eng->Release(); }
    if (v->cb) v->cb->Release();
    delete v;
}

Video* VideoOpen(const std::wstring& path, HWND notifyWnd, UINT notifyMsg, bool startMuted, std::wstring& err) {
    if (!MediaInit()) { err = T(L"Windows 미디어 기능이 없습니다. (Windows N/KN 에디션은 \"미디어 기능 팩\" 설치가 필요합니다)"); return nullptr; }
    auto* v = new Video();
    v->cb = new Notify(notifyWnd, notifyMsg);
    IMFAttributes* attr = nullptr;
    HRESULT hr = pMFCreateAttributes(&attr, 3);
    if (SUCCEEDED(hr)) hr = attr->SetUnknown(kMF_MEDIA_ENGINE_CALLBACK, static_cast<IUnknown*>(v->cb));
    if (SUCCEEDED(hr)) hr = attr->SetUINT32(kMF_MEDIA_ENGINE_VIDEO_OUTPUT_FORMAT, DXGI_FORMAT_B8G8R8A8_UNORM);
    if (SUCCEEDED(hr) && g_dxgi) hr = attr->SetUnknown(kMF_MEDIA_ENGINE_DXGI_MANAGER, g_dxgi);
    if (SUCCEEDED(hr)) hr = g_factory->CreateInstance(0, attr, &v->eng);
    if (attr) attr->Release();
    if (FAILED(hr) || !v->eng) { err = T(L"동영상 엔진을 만들 수 없습니다."); VideoClose(v); return nullptr; }
    v->eng->SetLoop(TRUE);
    v->eng->SetMuted(startMuted ? TRUE : FALSE);
    v->eng->SetAutoPlay(TRUE);
    wchar_t url[4096];
    DWORD n = 4096;
    if (FAILED(UrlCreateFromPathW(path.c_str(), url, &n, 0))) wcsncpy(url, path.c_str(), 4096 - 1);
    BSTR b = SysAllocString(url);
    hr = v->eng->SetSource(b);
    SysFreeString(b);
    if (FAILED(hr)) { err = T(L"동영상을 열 수 없습니다."); VideoClose(v); return nullptr; }
    // wait (without pumping) until the size is known; callbacks arrive on MF threads
    DWORD wr = WaitForSingleObject(v->cb->ready, 15000);
    if (wr != WAIT_OBJECT_0 || v->cb->failed) {
        err = (wr != WAIT_OBJECT_0) ? T(L"동영상을 여는 데 시간이 너무 오래 걸립니다.")
                                    : T(L"이 동영상 형식(코덱)을 재생할 수 없습니다. HEVC 등은 Microsoft Store 확장이 필요할 수 있습니다.");
        VideoClose(v);
        return nullptr;
    }
    if (!v->eng->HasVideo()) { err = T(L"영상 트랙이 없는 파일입니다."); VideoClose(v); return nullptr; }
    DWORD cx = 0, cy = 0;
    v->eng->GetNativeVideoSize(&cx, &cy);
    if (!cx || !cy) { err = T(L"영상 크기를 알 수 없습니다."); VideoClose(v); return nullptr; }
    v->w = (int)cx;
    v->h = (int)cy;
    return v;
}

int VideoW(const Video* v) { return v ? v->w : 1; }
int VideoH(const Video* v) { return v ? v->h : 1; }

bool VideoTick(Video* v) {
    if (!v || !v->eng) return false;
    LONGLONG pts = 0;
    if (v->eng->OnVideoStreamTick(&pts) == S_OK) { v->gotFrame = true; return true; }
    return false;
}
bool VideoHasFrame(const Video* v) { return v && v->gotFrame; }

// Copy the normalized source rect [u0,v0]-[u1,v1] of the current frame, scaled to dw x dh.
bool VideoGrab(Video* v, double u0, double v0, double u1, double v1, int dw, int dh, Pixels& out) {
    if (!v || !v->eng || dw <= 0 || dh <= 0 || !v->gotFrame) return false;
    MFVideoNormalizedRect src = {(float)std::max(0.0, u0), (float)std::max(0.0, v0), (float)std::min(1.0, u1),
                                 (float)std::min(1.0, v1)};
    RECT dst = {0, 0, dw, dh};
    MFARGB border = {0, 0, 0, 255};
    Pixels p;
    p.w = dw; p.h = dh;
    try { p.px.resize((size_t)dw * dh); } catch (...) { return false; }
    if (g_dev) {
        if (!v->rt || v->tw != dw || v->th != dh) {
            FreeTargets(v);
            D3D11_TEXTURE2D_DESC d = {};
            d.Width = (UINT)dw; d.Height = (UINT)dh; d.MipLevels = 1; d.ArraySize = 1;
            d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1;
            d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &v->rt))) return false;
            d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &v->staging))) { FreeTargets(v); return false; }
            v->tw = dw; v->th = dh;
        }
        if (FAILED(v->eng->TransferVideoFrame(v->rt, &src, &dst, &border))) return false;
        g_ctx->CopyResource(v->staging, v->rt);
        D3D11_MAPPED_SUBRESOURCE m = {};
        if (FAILED(g_ctx->Map(v->staging, 0, D3D11_MAP_READ, 0, &m))) return false;
        for (int y = 0; y < dh; ++y) {
            const uint32_t* s = (const uint32_t*)((const BYTE*)m.pData + (size_t)y * m.RowPitch);
            uint32_t* d = &p.px[(size_t)y * dw];
            for (int x = 0; x < dw; ++x) d[x] = s[x] | 0xFF000000u;  // video is opaque
        }
        g_ctx->Unmap(v->staging, 0);
    } else {
        if (!v->wic || v->ww != dw || v->wh != dh) {
            FreeTargets(v);
            if (!Wic() || FAILED(Wic()->CreateBitmap((UINT)dw, (UINT)dh, GUID_WICPixelFormat32bppBGRA, WICBitmapCacheOnLoad, &v->wic)))
                return false;
            v->ww = dw; v->wh = dh;
        }
        if (FAILED(v->eng->TransferVideoFrame(v->wic, &src, &dst, &border))) return false;
        IWICBitmapLock* lk = nullptr;
        WICRect rc = {0, 0, dw, dh};
        if (FAILED(v->wic->Lock(&rc, WICBitmapLockRead, &lk))) return false;
        UINT stride = 0, size = 0;
        BYTE* data = nullptr;
        lk->GetStride(&stride);
        lk->GetDataPointer(&size, &data);
        for (int y = 0; y < dh && data; ++y) {
            const uint32_t* s = (const uint32_t*)(data + (size_t)y * stride);
            uint32_t* d = &p.px[(size_t)y * dw];
            for (int x = 0; x < dw; ++x) d[x] = s[x] | 0xFF000000u;
        }
        lk->Release();
    }
    out = std::move(p);
    return true;
}

void VideoPlay(Video* v) { if (v && v->eng) v->eng->Play(); }
void VideoPause(Video* v) { if (v && v->eng) v->eng->Pause(); }
bool VideoPaused(const Video* v) { return !v || !v->eng || v->eng->IsPaused(); }
double VideoTime(const Video* v) { return (v && v->eng) ? v->eng->GetCurrentTime() : 0.0; }
double VideoDuration(const Video* v) {
    if (!v || !v->eng) return 0.0;
    double d = v->eng->GetDuration();
    return (std::isfinite(d) && d > 0) ? d : 0.0;
}
void VideoSeek(Video* v, double t) {
    if (!v || !v->eng) return;
    double d = VideoDuration(v);
    if (d > 0) t = std::max(0.0, std::min(t, d - 0.001));
    else t = std::max(0.0, t);
    v->eng->SetCurrentTime(t);
}
void VideoSetMuted(Video* v, bool m) { if (v && v->eng) v->eng->SetMuted(m ? TRUE : FALSE); }
void VideoSetVolume(Video* v, double vol) { if (v && v->eng) v->eng->SetVolume(std::max(0.0, std::min(1.0, vol))); }
double VideoVolume(const Video* v) { return (v && v->eng) ? v->eng->GetVolume() : 0.0; }
void VideoSetLoop(Video* v, bool l) { if (v && v->eng) v->eng->SetLoop(l ? TRUE : FALSE); }
bool VideoLoop(const Video* v) { return v && v->eng && v->eng->GetLoop(); }
void VideoSetRate(Video* v, double r) {
    if (!v || !v->eng) return;
    v->eng->SetDefaultPlaybackRate(r);
    v->eng->SetPlaybackRate(r);
}
double VideoRate(const Video* v) { return (v && v->eng) ? v->eng->GetPlaybackRate() : 1.0; }
bool VideoHasAudio(const Video* v) { return v && v->eng && v->eng->HasAudio(); }
