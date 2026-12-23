// Smart Viewer - vector documents (Adobe Illustrator .ai with PDF content, and .pdf) via PDFium.
// pdfium.dll is loaded on demand from the program folder; without it images/videos keep working.
// Pages are rendered at the exact display size, so zooming stays sharp.
#include "common.h"
#include "../third_party/pdfium/include/fpdfview.h"
#include "model3d.h"

namespace {
HMODULE g_pdf = nullptr;
int g_state = 0;  // 0 untried, 1 ok, -1 missing

decltype(&FPDF_InitLibrary) pInit;
decltype(&FPDF_LoadMemDocument64) pLoadMem64;
decltype(&FPDF_LoadMemDocument) pLoadMem;
decltype(&FPDF_GetLastError) pLastError;
decltype(&FPDF_GetPageCount) pPageCount;
decltype(&FPDF_LoadPage) pLoadPage;
decltype(&FPDF_ClosePage) pClosePage;
decltype(&FPDF_CloseDocument) pCloseDoc;
decltype(&FPDF_GetPageWidthF) pPageW;
decltype(&FPDF_GetPageHeightF) pPageH;
decltype(&FPDFBitmap_CreateEx) pBmpCreate;
decltype(&FPDFBitmap_FillRect) pBmpFill;
decltype(&FPDFBitmap_Destroy) pBmpDestroy;
decltype(&FPDF_RenderPageBitmap) pRender;

template <class F> bool Load(F& fn, const char* name) {
    fn = (F)GetProcAddress(g_pdf, name);
    return fn != nullptr;
}

bool PdfInit() {
    if (g_state) return g_state > 0;
    g_state = -1;
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir = exe;
    size_t k = dir.find_last_of(L"\\/");
    if (k != std::wstring::npos) dir.resize(k);
    g_pdf = LoadLibraryExW((dir + L"\\pdfium.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!g_pdf) return false;
    bool ok = Load(pInit, "FPDF_InitLibrary") && Load(pLoadMem, "FPDF_LoadMemDocument") && Load(pLastError, "FPDF_GetLastError") &&
              Load(pPageCount, "FPDF_GetPageCount") && Load(pLoadPage, "FPDF_LoadPage") && Load(pClosePage, "FPDF_ClosePage") &&
              Load(pCloseDoc, "FPDF_CloseDocument") && Load(pPageW, "FPDF_GetPageWidthF") && Load(pPageH, "FPDF_GetPageHeightF") &&
              Load(pBmpCreate, "FPDFBitmap_CreateEx") && Load(pBmpFill, "FPDFBitmap_FillRect") && Load(pBmpDestroy, "FPDFBitmap_Destroy") &&
              Load(pRender, "FPDF_RenderPageBitmap");
    Load(pLoadMem64, "FPDF_LoadMemDocument64");  // optional (newer builds)
    if (!ok) return false;
    pInit();
    g_state = 1;
    return true;
}
}  // namespace

struct VecDoc {
    std::vector<char> data;  // PDFium reads from this buffer for the document's lifetime
    FPDF_DOCUMENT doc = nullptr;
    FPDF_PAGE page = nullptr;
    int pageIdx = 0, pageCount = 0;
    double pw = 1, ph = 1;  // page size in points (1 pt = 1 px at 100%, like Illustrator)
    // 3D model (FBX / OBJ / glTF / GLB / STL): rendered by model3d.cpp instead of PDFium
    m3d::Model* model = nullptr;
    m3d::View view;
};

namespace {
std::string Utf8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
std::wstring Wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    for (auto& c : w) if (c == L'/') c = L'\\';
    return w;
}
bool ReadAll(const std::wstring& path, std::vector<uint8_t>& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    GetFileSizeEx(h, &sz);
    bool ok = sz.QuadPart >= 0 && sz.QuadPart < (1LL << 31);
    if (ok) {
        try { out.resize((size_t)sz.QuadPart); } catch (...) { ok = false; }
    }
    DWORD rd = 0;
    if (ok && !out.empty()) ok = ReadFile(h, out.data(), (DWORD)out.size(), &rd, nullptr) && rd == out.size();
    CloseHandle(h);
    return ok;
}
// textures are kept at most 1024 px so a scene full of 4K maps stays light
bool DecodeTex(const void* data, size_t size, const std::string& path, m3d::Tex& out) {
    Pixels p;
    std::wstring fmt, err;
    if (data) {
        std::vector<BYTE> b((const BYTE*)data, (const BYTE*)data + size);
        if (!DecodeBytes(b, p)) return false;
    } else {
        std::wstring w = Wide(path);
        if (w.empty() || GetFileAttributesW(w.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
        if (!LoadImageFile(w, p, fmt, err)) return false;
    }
    if (p.empty()) return false;
    if (p.w > 1024 || p.h > 1024) {
        double f = 1024.0 / std::max(p.w, p.h);
        Pixels s;
        if (ScalePixels(p, std::max(1, (int)(p.w * f)), std::max(1, (int)(p.h * f)), s, 3)) p = std::move(s);
    }
    out.w = p.w;
    out.h = p.h;
    out.px = std::move(p.px);
    return true;
}
const int kCanvasW = 1280, kCanvasH = 960;
}  // namespace

bool IsModelExt(const std::wstring& path) {
    return HasExt(path, L".fbx") || HasExt(path, L".obj") || HasExt(path, L".gltf") || HasExt(path, L".glb") || HasExt(path, L".stl");
}
bool VecIsModel(const VecDoc* v) { return v && v->model; }
void VecOrbit(VecDoc* v, float yaw, float pitch) {
    if (!v || !v->model) return;
    v->view.yaw = std::fmod(yaw, 360.f);
    v->view.pitch = std::max(-89.f, std::min(89.f, pitch));
}
void VecViewAngles(const VecDoc* v, float& yaw, float& pitch) {
    yaw = v && v->model ? v->view.yaw : 0;
    pitch = v && v->model ? v->view.pitch : 0;
}
void VecResetView(VecDoc* v) {
    if (!v || !v->model) return;
    bool w = v->view.wire;
    v->view = m3d::View();
    v->view.wire = w;
}
void VecSetWire(VecDoc* v, bool on) { if (v && v->model) v->view.wire = on; }
bool VecWire(const VecDoc* v) { return v && v->model && v->view.wire; }
std::wstring VecModelInfo(const VecDoc* v, bool* truncated) {
    if (!v || !v->model) return L"";
    if (truncated) *truncated = v->model->truncated;
    std::wstring s = Wide(v->model->format);
    wchar_t b[96];
    swprintf(b, 96, T(L"  ·  삼각형 %zu개  ·  재질 %zu개"), v->model->tris(), v->model->mats.size());
    return s + b;
}
const wchar_t* VecFormatName(const VecDoc* v, const std::wstring& path) {
    if (v && v->model) {
        static std::wstring f;
        f = Wide(v->model->format);
        return f.c_str();
    }
    return HasExt(path, L".ai") ? L"AI" : L"PDF";
}

bool IsVectorExt(const std::wstring& path) { return HasExt(path, L".ai") || HasExt(path, L".pdf") || IsModelExt(path); }

void VecClose(VecDoc* v) {
    if (!v) return;
    delete v->model;
    if (v->page) pClosePage(v->page);
    if (v->doc) pCloseDoc(v->doc);
    delete v;
}

bool VecSetPage(VecDoc* v, int idx) {
    if (v && v->model) return idx == 0;
    if (!v || !v->doc || idx < 0 || idx >= v->pageCount) return false;
    FPDF_PAGE p = pLoadPage(v->doc, idx);
    if (!p) return false;
    if (v->page) pClosePage(v->page);
    v->page = p;
    v->pageIdx = idx;
    v->pw = std::max(1.0, (double)pPageW(p));
    v->ph = std::max(1.0, (double)pPageH(p));
    return true;
}

VecDoc* VecOpen(const std::wstring& path, std::wstring& err) {
    if (IsModelExt(path)) {
        auto* v = new VecDoc();
        v->model = new m3d::Model();
        std::string e;
        m3d::FileReader rd = [](const std::string& p, std::vector<uint8_t>& out) { return ReadAll(Wide(p), out); };
        bool ok = false;
        try { ok = m3d::Load(Utf8(path), *v->model, e, rd, DecodeTex); } catch (...) { ok = false; e = "memory"; }
        if (!ok) {
            if (e == "draco") err = T(L"Draco로 압축된 glTF는 지원하지 않습니다.");
            else if (e == "empty") err = T(L"이 파일에는 표시할 3D 메시가 없습니다.");
            else if (e == "read") err = T(L"파일을 읽을 수 없습니다.");
            else if (e == "memory") err = T(L"메모리가 부족합니다.");
            else err = T(L"3D 파일을 읽지 못했습니다. 손상되었거나 지원하지 않는 버전입니다.");
            VecClose(v);
            return nullptr;
        }
        v->pw = kCanvasW;
        v->ph = kCanvasH;
        v->pageCount = 1;
        return v;
    }
    if (!PdfInit()) { err = T(L"PDF 엔진(pdfium.dll)이 없습니다. Smart Viewer를 다시 설치해 주세요."); return nullptr; }
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = T(L"파일을 열 수 없습니다."); return nullptr; }
    LARGE_INTEGER sz{};
    GetFileSizeEx(h, &sz);
    if (sz.QuadPart <= 0 || sz.QuadPart > (1LL << 31)) { CloseHandle(h); err = T(L"파일이 너무 크거나 비어 있습니다."); return nullptr; }
    auto* v = new VecDoc();
    try { v->data.resize((size_t)sz.QuadPart); } catch (...) { CloseHandle(h); delete v; err = T(L"메모리가 부족합니다."); return nullptr; }
    DWORD rd = 0;
    BOOL ok = ReadFile(h, v->data.data(), (DWORD)v->data.size(), &rd, nullptr);
    CloseHandle(h);
    if (!ok || rd != v->data.size()) { delete v; err = T(L"파일을 읽을 수 없습니다."); return nullptr; }
    v->doc = pLoadMem64 ? pLoadMem64(v->data.data(), v->data.size(), nullptr) : pLoadMem(v->data.data(), (int)v->data.size(), nullptr);
    if (!v->doc) {
        unsigned long e = pLastError();
        if (e == FPDF_ERR_PASSWORD) err = T(L"암호가 걸린 문서라 열 수 없습니다.");
        else if (e == FPDF_ERR_SECURITY) err = T(L"지원하지 않는 보안 방식의 문서입니다.");
        else if (HasExt(path, L".ai")) err = T(L"PDF 호환 없이 저장된 AI 파일이거나 손상된 파일입니다. (일러스트레이터에서 'PDF 호환 파일 만들기'를 켜고 저장해 주세요)");
        else err = T(L"PDF 형식이 아니거나 손상된 파일입니다.");
        delete v;
        return nullptr;
    }
    v->pageCount = pPageCount(v->doc);
    if (v->pageCount <= 0 || !VecSetPage(v, 0)) { err = T(L"페이지가 없는 문서입니다."); VecClose(v); return nullptr; }
    return v;
}

int VecW(const VecDoc* v) { return v ? std::max(1, (int)std::lround(v->pw)) : 1; }
int VecH(const VecDoc* v) { return v ? std::max(1, (int)std::lround(v->ph)) : 1; }
int VecPage(const VecDoc* v) { return v ? v->pageIdx : 0; }
int VecPageCount(const VecDoc* v) { return v ? v->pageCount : 0; }

// Render the normalized page rect [u0,v0]-[u1,v1] into dw x dh premultiplied pixels.
bool VecRender(VecDoc* v, double u0, double v0, double u1, double v1, int dw, int dh, bool transparent, bool fast, Pixels& out) {
    if (v && v->model) {
        if (dw <= 0 || dh <= 0 || u1 <= u0 || v1 <= v0) return false;
        Pixels p;
        p.w = dw;
        p.h = dh;
        try { m3d::Render(*v->model, v->view, kCanvasW, kCanvasH, u0, v0, u1, v1, dw, dh, transparent, fast, p.px); } catch (...) { return false; }
        out = std::move(p);
        return true;
    }
    if (!v || !v->page || dw <= 0 || dh <= 0 || u1 <= u0 || v1 <= v0) return false;
    const double fullW = dw / (u1 - u0), fullH = dh / (v1 - v0);
    if (fullW > 2.0e9 || fullH > 2.0e9) return false;
    Pixels p;
    p.w = dw; p.h = dh;
    try { p.px.resize((size_t)dw * dh); } catch (...) { return false; }
    FPDF_BITMAP bmp = pBmpCreate(dw, dh, FPDFBitmap_BGRA, p.px.data(), dw * 4);
    if (!bmp) return false;
    pBmpFill(bmp, 0, 0, dw, dh, transparent ? 0x00000000u : 0xFFFFFFFFu);
    int flags = FPDF_ANNOT;
    if (fast) flags |= FPDF_RENDER_NO_SMOOTHTEXT | FPDF_RENDER_NO_SMOOTHIMAGE | FPDF_RENDER_NO_SMOOTHPATH;
    pRender(bmp, v->page, -(int)std::lround(u0 * fullW), -(int)std::lround(v0 * fullH), (int)std::lround(fullW),
            (int)std::lround(fullH), 0, flags);
    pBmpDestroy(bmp);
    if (transparent) {  // PDFium gives straight alpha; the viewer works premultiplied
        for (auto& c : p.px) {
            uint32_t a = c >> 24;
            if (a == 255) continue;
            if (a == 0) { c = 0; continue; }
            uint32_t b = (c & 0xFF) * a / 255, g = ((c >> 8) & 0xFF) * a / 255, r = ((c >> 16) & 0xFF) * a / 255;
            c = (a << 24) | (r << 16) | (g << 8) | b;
        }
    } else {
        for (auto& c : p.px) c |= 0xFF000000u;
    }
    out = std::move(p);
    return true;
}
