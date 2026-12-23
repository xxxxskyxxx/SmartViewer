// Smart Viewer - image decoding / transforming / encoding via WIC
#include "common.h"

// one factory per thread (the compression preview runs a worker thread)
static thread_local IWICImagingFactory* g_wic = nullptr;

IWICImagingFactory* Wic() { return g_wic; }

void WicShutdown() {
    if (g_wic) { g_wic->Release(); g_wic = nullptr; }
}

bool WicInit() {
    if (g_wic) return true;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IWICImagingFactory, (void**)&g_wic);
    if (FAILED(hr)) {
        // CLSID_WICImagingFactory1 fallback (Windows 7)
        static const GUID CLSID_WICFactory1 =
            {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
        hr = CoCreateInstance(CLSID_WICFactory1, nullptr, CLSCTX_INPROC_SERVER,
                              IID_IWICImagingFactory, (void**)&g_wic);
    }
    return SUCCEEDED(hr);
}

// A zero-copy IWICBitmapSource over a pixel buffer.
class MemSource : public IWICBitmapSource {
    LONG ref_ = 1;
    const uint32_t* px_;
    UINT w_, h_;
    WICPixelFormatGUID pf_;
public:
    MemSource(const uint32_t* p, UINT w, UINT h, REFGUID pf) : px_(p), w_(w), h_(h), pf_(pf) {}
    virtual ~MemSource() {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IWICBitmapSource)) {
            *ppv = static_cast<IWICBitmapSource*>(this);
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
    HRESULT STDMETHODCALLTYPE GetSize(UINT* w, UINT* h) override {
        if (!w || !h) return E_POINTER;
        *w = w_; *h = h_;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelFormat(WICPixelFormatGUID* pf) override {
        if (!pf) return E_POINTER;
        *pf = pf_;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetResolution(double* x, double* y) override {
        if (!x || !y) return E_POINTER;
        *x = 96.0; *y = 96.0;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CopyPalette(IWICPalette*) override { return WINCODEC_ERR_PALETTEUNAVAILABLE; }
    HRESULT STDMETHODCALLTYPE CopyPixels(const WICRect* prc, UINT stride, UINT size, BYTE* buf) override {
        WICRect r = prc ? *prc : WICRect{0, 0, (INT)w_, (INT)h_};
        if (r.X < 0 || r.Y < 0 || r.Width < 0 || r.Height < 0 ||
            r.X + r.Width > (INT)w_ || r.Y + r.Height > (INT)h_) return E_INVALIDARG;
        if (r.Width == 0 || r.Height == 0) return S_OK;
        UINT rowBytes = (UINT)r.Width * 4;
        if (stride < rowBytes) return E_INVALIDARG;
        if ((UINT64)size < (UINT64)stride * (r.Height - 1) + rowBytes) return E_INVALIDARG;
        for (INT y = 0; y < r.Height; ++y)
            memcpy(buf + (size_t)y * stride, px_ + (size_t)(r.Y + y) * w_ + r.X, rowBytes);
        return S_OK;
    }
};

template <class T> static void SafeRelease(T*& p) { if (p) { p->Release(); p = nullptr; } }

static const wchar_t* kImageExts[] = {
    L".jpg", L".jpeg", L".jpe", L".jfif", L".png", L".bmp", L".dib", L".gif", L".tif", L".tiff",
    L".ico", L".webp", L".heic", L".heif", L".avif", L".jxr", L".wdp", L".hdp", L".dds", L".jxl"
};

bool HasExt(const std::wstring& path, const wchar_t* ext) {
    const wchar_t* e = PathFindExtensionW(path.c_str());
    return e && _wcsicmp(e, ext) == 0;
}

bool IsImageExt(const std::wstring& path) {
    for (auto e : kImageExts) if (HasExt(path, e)) return true;
    return Is3DThumbExt(path);  // 3D scene files are shown through their stored preview image
}

const wchar_t* FmtExt(Fmt f) {
    switch (f) {
        case Fmt::PNG: return L"png";
        case Fmt::JPG: return L"jpg";
        case Fmt::BMP: return L"bmp";
        case Fmt::TIFF: return L"tif";
        case Fmt::GIF: return L"gif";
        case Fmt::ICO: return L"ico";
    }
    return L"png";
}

const wchar_t* FmtName(Fmt f) {
    switch (f) {
        case Fmt::PNG: return L"PNG";
        case Fmt::JPG: return L"JPG";
        case Fmt::BMP: return L"BMP";
        case Fmt::TIFF: return L"TIFF";
        case Fmt::GIF: return L"GIF";
        case Fmt::ICO: return L"ICO";
    }
    return L"PNG";
}

static std::wstring ContainerName(const GUID& g) {
    if (IsEqualGUID(g, GUID_ContainerFormatJpeg)) return L"JPEG";
    if (IsEqualGUID(g, GUID_ContainerFormatPng)) return L"PNG";
    if (IsEqualGUID(g, GUID_ContainerFormatBmp)) return L"BMP";
    if (IsEqualGUID(g, GUID_ContainerFormatGif)) return L"GIF";
    if (IsEqualGUID(g, GUID_ContainerFormatTiff)) return L"TIFF";
    if (IsEqualGUID(g, GUID_ContainerFormatIco)) return L"ICO";
    if (IsEqualGUID(g, GUID_ContainerFormatWmp)) return L"JPEG XR";
    return L"";
}

// rot: quarter turns clockwise, applied first; then flips.
void TransformPixels(const Pixels& in, Pixels& out, int rot, bool flipH, bool flipV) {
    rot = ((rot % 4) + 4) % 4;
    const int W = in.w, H = in.h;
    const int ow = (rot & 1) ? H : W;
    const int oh = (rot & 1) ? W : H;
    Pixels tmp;
    tmp.w = ow; tmp.h = oh;
    tmp.px.resize((size_t)ow * oh);
    const uint32_t* s = in.px.data();
    uint32_t* d = tmp.px.data();
    for (int oy = 0; oy < oh; ++oy) {
        int fy = flipV ? (oh - 1 - oy) : oy;   // coordinate in rotated (pre-flip) space
        uint32_t* row = d + (size_t)oy * ow;
        for (int ox = 0; ox < ow; ++ox) {
            int fx = flipH ? (ow - 1 - ox) : ox;
            int sx, sy;
            switch (rot) {
                case 0: sx = fx; sy = fy; break;
                case 1: sx = fy; sy = H - 1 - fx; break;          // 90 cw
                case 2: sx = W - 1 - fx; sy = H - 1 - fy; break;  // 180
                default: sx = W - 1 - fy; sy = fx; break;         // 270 cw
            }
            row[ox] = s[(size_t)sy * W + sx];
        }
    }
    out = std::move(tmp);
}

bool LoadImageFile(const std::wstring& path, Pixels& out, std::wstring& fmtName, std::wstring& err) {
    if (!g_wic) { err = L"WIC unavailable"; return false; }
    if (Is3DThumbExt(path)) return Load3DThumb(path, out, fmtName, err);
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* conv = nullptr;
    IWICMetadataQueryReader* meta = nullptr;
    bool ok = false;
    int orientation = 1;
    HRESULT hr = g_wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                  WICDecodeMetadataCacheOnDemand, &dec);
    if (FAILED(hr)) { err = T(L"지원하지 않는 형식이거나 열 수 없는 파일입니다."); goto done; }
    {
        GUID cf{};
        if (SUCCEEDED(dec->GetContainerFormat(&cf))) fmtName = ContainerName(cf);
        if (fmtName.empty()) {
            const wchar_t* e = PathFindExtensionW(path.c_str());
            fmtName = (e && *e) ? std::wstring(e + 1) : L"?";
            for (auto& c : fmtName) c = (wchar_t)towupper(c);
        }
    }
    hr = dec->GetFrame(0, &frame);
    if (FAILED(hr)) { err = T(L"이미지 프레임을 읽을 수 없습니다."); goto done; }
    if (SUCCEEDED(frame->GetMetadataQueryReader(&meta)) && meta) {
        PROPVARIANT v; PropVariantInit(&v);
        if (SUCCEEDED(meta->GetMetadataByName(L"System.Photo.Orientation", &v))) {
            if (v.vt == VT_UI2) orientation = v.uiVal;
        } else {
            PropVariantClear(&v);
            PropVariantInit(&v);
            if (SUCCEEDED(meta->GetMetadataByName(L"/app1/ifd/{ushort=274}", &v)) && v.vt == VT_UI2)
                orientation = v.uiVal;
        }
        PropVariantClear(&v);
    }
    {
        UINT w = 0, h = 0;
        frame->GetSize(&w, &h);
        if (w == 0 || h == 0 || (UINT64)w * h > 400000000ULL) { err = T(L"이미지 크기가 너무 큽니다."); goto done; }
        hr = g_wic->CreateFormatConverter(&conv);
        if (FAILED(hr)) goto done;
        hr = conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                              WICBitmapPaletteTypeMedianCut);
        if (FAILED(hr)) { err = T(L"픽셀 형식을 변환할 수 없습니다."); goto done; }
        Pixels p;
        p.w = (int)w; p.h = (int)h;
        try { p.px.resize((size_t)w * h); } catch (...) { err = T(L"메모리가 부족합니다."); goto done; }
        hr = conv->CopyPixels(nullptr, w * 4, (UINT)(w * h * 4), (BYTE*)p.px.data());
        if (FAILED(hr)) { err = T(L"이미지를 디코딩할 수 없습니다."); goto done; }
        // EXIF orientation -> bake into base pixels
        int rot = 0; bool fh = false;
        switch (orientation) {
            case 2: fh = true; break;
            case 3: rot = 2; break;
            case 4: rot = 2; fh = true; break;
            case 5: rot = 1; fh = true; break;
            case 6: rot = 1; break;
            case 7: rot = 3; fh = true; break;
            case 8: rot = 3; break;
            default: break;
        }
        if (rot || fh) TransformPixels(p, out, rot, fh, false);
        else out = std::move(p);
        ok = true;
    }
done:
    SafeRelease(meta);
    SafeRelease(conv);
    SafeRelease(frame);
    SafeRelease(dec);
    return ok;
}

bool ScalePixels(const Pixels& in, int dw, int dh, Pixels& out, int mode) {
    if (in.empty() || dw <= 0 || dh <= 0) return false;
    if (dw == in.w && dh == in.h) { out = in; return true; }
    MemSource* src = new MemSource(in.px.data(), (UINT)in.w, (UINT)in.h, GUID_WICPixelFormat32bppPBGRA);
    IWICBitmapScaler* sc = nullptr;
    bool ok = false;
    if (SUCCEEDED(g_wic->CreateBitmapScaler(&sc))) {
        HRESULT hr = sc->Initialize(src, (UINT)dw, (UINT)dh, (WICBitmapInterpolationMode)mode);
        if (FAILED(hr) && mode > 3) {
            SafeRelease(sc);
            if (SUCCEEDED(g_wic->CreateBitmapScaler(&sc)))
                hr = sc->Initialize(src, (UINT)dw, (UINT)dh, WICBitmapInterpolationModeFant);
        }
        if (SUCCEEDED(hr)) {
            Pixels t;
            t.w = dw; t.h = dh;
            try { t.px.resize((size_t)dw * dh); } catch (...) { hr = E_OUTOFMEMORY; }
            if (SUCCEEDED(hr)) hr = sc->CopyPixels(nullptr, (UINT)dw * 4, (UINT)((size_t)dw * dh * 4), (BYTE*)t.px.data());
            if (SUCCEEDED(hr)) { out = std::move(t); ok = true; }
        }
    }
    SafeRelease(sc);
    src->Release();
    return ok;
}

// premultiplied -> straight alpha
static void Unpremultiply(const Pixels& in, std::vector<uint32_t>& out) {
    out.resize(in.px.size());
    for (size_t i = 0; i < in.px.size(); ++i) {
        uint32_t p = in.px[i];
        uint32_t a = p >> 24;
        if (a == 255) { out[i] = p; continue; }
        if (a == 0) { out[i] = 0; continue; }
        uint32_t b = (p & 0xFF) * 255 / a, g = ((p >> 8) & 0xFF) * 255 / a, r = ((p >> 16) & 0xFF) * 255 / a;
        if (b > 255) b = 255;
        if (g > 255) g = 255;
        if (r > 255) r = 255;
        out[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }
}

// composite over white, alpha -> 255
static void FlattenWhite(const Pixels& in, std::vector<uint32_t>& out) {
    out.resize(in.px.size());
    for (size_t i = 0; i < in.px.size(); ++i) {
        uint32_t p = in.px[i];
        uint32_t a = p >> 24;
        uint32_t inv = 255 - a;
        uint32_t b = (p & 0xFF) + inv, g = ((p >> 8) & 0xFF) + inv, r = ((p >> 16) & 0xFF) + inv;
        if (b > 255) b = 255;
        if (g > 255) g = 255;
        if (r > 255) r = 255;
        out[i] = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
}

// Encode a single frame into an initialized encoder.
static HRESULT EncodeFrame(IWICBitmapEncoder* enc, const Pixels& img, Fmt f, int quality, int colors) {
    IWICBitmapFrameEncode* fe = nullptr;
    IPropertyBag2* bag = nullptr;
    IWICFormatConverter* conv = nullptr;
    IWICPalette* pal = nullptr;
    MemSource* src = nullptr;
    std::vector<uint32_t> buf;
    HRESULT hr = enc->CreateNewFrame(&fe, &bag);
    if (FAILED(hr)) goto done;
    if (f == Fmt::JPG && bag) {
        PROPBAG2 opt = {};
        opt.pstrName = (LPOLESTR)L"ImageQuality";
        VARIANT v; VariantInit(&v);
        v.vt = VT_R4;
        v.fltVal = std::max(0.01f, std::min(1.0f, quality / 100.0f));
        bag->Write(1, &opt, &v);
    }
    if (f == Fmt::PNG && bag && colors == 0) {
        PROPBAG2 opt = {};
        opt.pstrName = (LPOLESTR)L"FilterOption";
        VARIANT v; VariantInit(&v);
        v.vt = VT_UI1;
        v.bVal = 6;  // WICPngFilterAdaptive: smallest lossless output
        bag->Write(1, &opt, &v);
    }
    hr = fe->Initialize(bag);
    if (FAILED(hr)) goto done;
    hr = fe->SetSize((UINT)img.w, (UINT)img.h);
    if (FAILED(hr)) goto done;
    {
        WICPixelFormatGUID srcPf;
        if (f == Fmt::JPG || f == Fmt::BMP) {
            FlattenWhite(img, buf);
            srcPf = GUID_WICPixelFormat32bppBGR;
        } else {
            Unpremultiply(img, buf);
            srcPf = GUID_WICPixelFormat32bppBGRA;
        }
        src = new MemSource(buf.data(), (UINT)img.w, (UINT)img.h, srcPf);
        WICPixelFormatGUID want;
        if (f == Fmt::JPG || f == Fmt::BMP) want = GUID_WICPixelFormat24bppBGR;
        else if (f == Fmt::GIF || colors > 0) want = GUID_WICPixelFormat8bppIndexed;
        else want = GUID_WICPixelFormat32bppBGRA;
        WICPixelFormatGUID pf = want;
        hr = fe->SetPixelFormat(&pf);
        if (FAILED(hr)) goto done;
        IWICBitmapSource* toWrite = src;
        if (f == Fmt::GIF || (colors > 0 && IsEqualGUID(pf, GUID_WICPixelFormat8bppIndexed))) {
            bool hasAlpha = false;
            for (uint32_t p : img.px) if ((p >> 24) != 255) { hasAlpha = true; break; }
            UINT ncol = (UINT)std::max(2, std::min(256, colors > 0 ? colors : 256));
            hr = g_wic->CreatePalette(&pal);
            if (FAILED(hr)) goto done;
            hr = pal->InitializeFromBitmap(src, ncol, (f == Fmt::GIF || hasAlpha) ? TRUE : FALSE);
            if (FAILED(hr)) goto done;
            hr = fe->SetPalette(pal);
            if (FAILED(hr)) goto done;
            hr = g_wic->CreateFormatConverter(&conv);
            if (FAILED(hr)) goto done;
            hr = conv->Initialize(src, pf, WICBitmapDitherTypeErrorDiffusion, pal, 50.0, WICBitmapPaletteTypeCustom);
            if (FAILED(hr)) goto done;
            toWrite = conv;
        } else if (!IsEqualGUID(pf, srcPf)) {
            hr = g_wic->CreateFormatConverter(&conv);
            if (FAILED(hr)) goto done;
            hr = conv->Initialize(src, pf, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeMedianCut);
            if (FAILED(hr)) goto done;
            toWrite = conv;
        }
        hr = fe->WriteSource(toWrite, nullptr);
        if (FAILED(hr)) goto done;
        hr = fe->Commit();
    }
done:
    SafeRelease(conv);
    SafeRelease(pal);
    if (src) src->Release();
    SafeRelease(bag);
    SafeRelease(fe);
    return hr;
}

static HRESULT EncodeToStream(IStream* stream, const Pixels& img, Fmt f, int quality, int colors = 0) {
    GUID container;
    switch (f) {
        case Fmt::JPG: container = GUID_ContainerFormatJpeg; break;
        case Fmt::BMP: container = GUID_ContainerFormatBmp; break;
        case Fmt::TIFF: container = GUID_ContainerFormatTiff; break;
        case Fmt::GIF: container = GUID_ContainerFormatGif; break;
        default: container = GUID_ContainerFormatPng; break;
    }
    IWICBitmapEncoder* enc = nullptr;
    HRESULT hr = g_wic->CreateEncoder(container, nullptr, &enc);
    if (SUCCEEDED(hr)) hr = enc->Initialize(stream, WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = EncodeFrame(enc, img, f, quality, colors);
    if (SUCCEEDED(hr)) hr = enc->Commit();
    SafeRelease(enc);
    return hr;
}

bool EncodePng(const Pixels& img, std::vector<BYTE>& out) { return EncodeBytes(img, Fmt::PNG, 100, 0, out); }

bool EncodeBytes(const Pixels& img, Fmt f, int quality, int colors, std::vector<BYTE>& out) {
    if (!g_wic || img.empty()) return false;
    IStream* st = nullptr;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &st))) return false;
    HRESULT hr = EncodeToStream(st, img, f, quality, colors);
    if (SUCCEEDED(hr)) {
        STATSTG stat = {};
        hr = st->Stat(&stat, STATFLAG_NONAME);
        if (SUCCEEDED(hr)) {
            LARGE_INTEGER zero = {};
            st->Seek(zero, STREAM_SEEK_SET, nullptr);
            out.resize((size_t)stat.cbSize.QuadPart);
            ULONG read = 0;
            hr = st->Read(out.data(), (ULONG)out.size(), &read);
            if (SUCCEEDED(hr) && read != out.size()) hr = E_FAIL;
        }
    }
    st->Release();
    return SUCCEEDED(hr);
}

// Multi-resolution .ico with PNG-compressed entries
static bool WriteIco(const Pixels& img, const std::wstring& path, std::wstring& err) {
    const int sizes[] = {256, 128, 64, 48, 32, 24, 16};
    std::vector<std::vector<BYTE>> pngs;
    std::vector<int> dims;
    for (int s : sizes) {
        double k = std::min((double)s / img.w, (double)s / img.h);
        int dw = std::max(1, (int)std::lround(img.w * k));
        int dh = std::max(1, (int)std::lround(img.h * k));
        Pixels scaled;
        if (!ScalePixels(img, dw, dh, scaled, 4)) { err = T(L"아이콘 크기 변환 실패"); return false; }
        Pixels sq;
        sq.w = s; sq.h = s;
        sq.px.assign((size_t)s * s, 0);
        int ox = (s - dw) / 2, oy = (s - dh) / 2;
        for (int y = 0; y < dh; ++y)
            memcpy(&sq.px[(size_t)(y + oy) * s + ox], &scaled.px[(size_t)y * dw], (size_t)dw * 4);
        std::vector<BYTE> png;
        if (!EncodePng(sq, png)) { err = T(L"PNG 인코딩 실패"); return false; }
        pngs.push_back(std::move(png));
        dims.push_back(s);
    }
    std::vector<BYTE> file;
    auto put16 = [&](uint16_t v) { file.push_back((BYTE)(v & 0xFF)); file.push_back((BYTE)(v >> 8)); };
    auto put32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) file.push_back((BYTE)((v >> (8 * i)) & 0xFF)); };
    put16(0); put16(1); put16((uint16_t)pngs.size());
    uint32_t offset = 6 + 16 * (uint32_t)pngs.size();
    for (size_t i = 0; i < pngs.size(); ++i) {
        file.push_back((BYTE)(dims[i] >= 256 ? 0 : dims[i]));
        file.push_back((BYTE)(dims[i] >= 256 ? 0 : dims[i]));
        file.push_back(0); file.push_back(0);
        put16(1); put16(32);
        put32((uint32_t)pngs[i].size());
        put32(offset);
        offset += (uint32_t)pngs[i].size();
    }
    for (auto& p : pngs) file.insert(file.end(), p.begin(), p.end());
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = T(L"파일을 만들 수 없습니다."); return false; }
    DWORD wr = 0;
    BOOL ok = WriteFile(h, file.data(), (DWORD)file.size(), &wr, nullptr);
    CloseHandle(h);
    if (!ok || wr != file.size()) { err = T(L"파일 쓰기 실패"); return false; }
    return true;
}

bool SaveImage(const Pixels& img, const std::wstring& path, Fmt f, int quality, std::wstring& err) {
    if (img.empty()) { err = T(L"빈 이미지"); return false; }
    std::wstring tmp = path + L".svtmp";
    DeleteFileW(tmp.c_str());
    bool ok = false;
    if (f == Fmt::ICO) {
        ok = WriteIco(img, tmp, err);
    } else {
        IWICStream* st = nullptr;
        HRESULT hr = g_wic->CreateStream(&st);
        if (SUCCEEDED(hr)) hr = st->InitializeFromFilename(tmp.c_str(), GENERIC_WRITE);
        if (SUCCEEDED(hr)) hr = EncodeToStream(st, img, f, quality);
        SafeRelease(st);
        ok = SUCCEEDED(hr);
        if (!ok) {
            wchar_t b[96];
            swprintf(b, 96, T(L"인코딩 실패 (0x%08X)"), (unsigned)hr);
            err = b;
        }
    }
    if (ok) {
        if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
            err = T(L"파일을 저장할 수 없습니다. (다른 프로그램에서 사용 중인지 확인하세요)");
            ok = false;
        }
    }
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}

bool DecodeBytes(const std::vector<BYTE>& bytes, Pixels& out) {
    if (!g_wic || bytes.empty()) return false;
    IStream* st = SHCreateMemStream(bytes.data(), (UINT)bytes.size());
    if (!st) return false;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* fr = nullptr;
    IWICFormatConverter* cv = nullptr;
    bool ok = false;
    HRESULT hr = g_wic->CreateDecoderFromStream(st, nullptr, WICDecodeMetadataCacheOnDemand, &dec);
    if (SUCCEEDED(hr)) hr = dec->GetFrame(0, &fr);
    if (SUCCEEDED(hr)) hr = g_wic->CreateFormatConverter(&cv);
    if (SUCCEEDED(hr)) hr = cv->Initialize(fr, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeMedianCut);
    if (SUCCEEDED(hr)) {
        UINT w = 0, h = 0;
        cv->GetSize(&w, &h);
        Pixels p;
        p.w = (int)w; p.h = (int)h;
        try { p.px.resize((size_t)w * h); } catch (...) { hr = E_OUTOFMEMORY; }
        if (SUCCEEDED(hr)) hr = cv->CopyPixels(nullptr, w * 4, (UINT)((size_t)w * h * 4), (BYTE*)p.px.data());
        if (SUCCEEDED(hr)) { out = std::move(p); ok = true; }
    }
    SafeRelease(cv);
    SafeRelease(fr);
    SafeRelease(dec);
    st->Release();
    return ok;
}

// Scale `in` to a virtual full size fw x fh and return only the window (ox, oy, w, h).
bool ScaleRegion(const Pixels& in, int fw, int fh, int ox, int oy, int w, int h, Pixels& out, int mode) {
    if (in.empty() || fw <= 0 || fh <= 0 || w <= 0 || h <= 0) return false;
    ox = std::max(0, std::min(ox, fw - w));
    oy = std::max(0, std::min(oy, fh - h));
    if (w > fw) w = fw;
    if (h > fh) h = fh;
    Pixels t;
    t.w = w; t.h = h;
    try { t.px.resize((size_t)w * h); } catch (...) { return false; }
    if (fw == in.w && fh == in.h) {
        for (int y = 0; y < h; ++y) memcpy(&t.px[(size_t)y * w], &in.px[(size_t)(oy + y) * in.w + ox], (size_t)w * 4);
        out = std::move(t);
        return true;
    }
    MemSource* src = new MemSource(in.px.data(), (UINT)in.w, (UINT)in.h, GUID_WICPixelFormat32bppPBGRA);
    IWICBitmapScaler* sc = nullptr;
    bool ok = false;
    if (SUCCEEDED(g_wic->CreateBitmapScaler(&sc))) {
        HRESULT hr = sc->Initialize(src, (UINT)fw, (UINT)fh, (WICBitmapInterpolationMode)mode);
        if (FAILED(hr) && mode > 3) {
            SafeRelease(sc);
            if (SUCCEEDED(g_wic->CreateBitmapScaler(&sc)))
                hr = sc->Initialize(src, (UINT)fw, (UINT)fh, WICBitmapInterpolationModeFant);
        }
        if (SUCCEEDED(hr)) {
            WICRect rc = {ox, oy, w, h};
            hr = sc->CopyPixels(&rc, (UINT)w * 4, (UINT)((size_t)w * h * 4), (BYTE*)t.px.data());
        }
        if (SUCCEEDED(hr)) { out = std::move(t); ok = true; }
    }
    SafeRelease(sc);
    src->Release();
    return ok;
}
