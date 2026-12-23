// Smart Viewer - preview images stored inside 3D scene files (.max / .blend / .skp) and "open in 3ds Max"
#include "common.h"
#include "thumb3d_core.h"

static const wchar_t* k3DThumbExts[] = {L".max", L".blend", L".skp"};

bool Is3DThumbExt(const std::wstring& path) {
    for (auto e : k3DThumbExts) if (HasExt(path, e)) return true;
    return false;
}
bool IsMaxFile(const std::wstring& path) { return HasExt(path, L".max"); }

namespace {
struct File {
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit File(const std::wstring& p) {
        h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                        FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    ~File() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    bool ok() const { return h != INVALID_HANDLE_VALUE; }
    t3d::Reader reader() {
        HANDLE fh = h;
        return [fh](uint64_t off, void* buf, size_t len) {
            LARGE_INTEGER li;
            li.QuadPart = (LONGLONG)off;
            if (!SetFilePointerEx(fh, li, nullptr, FILE_BEGIN)) return false;
            DWORD got = 0;
            return ReadFile(fh, buf, (DWORD)len, &got, nullptr) && got == len;
        };
    }
};

std::wstring Widen(const std::string& s) { return std::wstring(s.begin(), s.end()); }

// Last resort for metafile thumbnails: let GDI play the WMF into a bitmap.
bool PlayWmf(const std::vector<uint8_t>& mfp, Pixels& out) {
    if (mfp.size() <= 8) return false;
    METAFILEPICT pict = {};
    pict.mm = (SHORT)t3d::U16(&mfp[0]);
    pict.xExt = (SHORT)t3d::U16(&mfp[2]);
    pict.yExt = (SHORT)t3d::U16(&mfp[4]);
    HENHMETAFILE emf = SetWinMetaFileBits((UINT)(mfp.size() - 8), &mfp[8], nullptr, &pict);
    if (!emf) return false;
    ENHMETAHEADER hdr = {};
    GetEnhMetaFileHeader(emf, sizeof hdr, &hdr);
    int w = hdr.rclBounds.right - hdr.rclBounds.left + 1, h = hdr.rclBounds.bottom - hdr.rclBounds.top + 1;
    if (pict.mm == MM_TEXT && pict.xExt > 0 && pict.yExt > 0) { w = pict.xExt; h = pict.yExt; }
    bool ok = false;
    if (w > 0 && h > 0 && w <= 4096 && h <= 4096) {
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HDC dc = CreateCompatibleDC(nullptr);
        HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bmp) {
            HGDIOBJ old = SelectObject(dc, bmp);
            RECT rc = {0, 0, w, h};
            FillRect(dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
            ok = PlayEnhMetaFile(dc, emf, &rc) != FALSE;
            GdiFlush();
            if (ok) {
                out.w = w;
                out.h = h;
                out.px.assign((const uint32_t*)bits, (const uint32_t*)bits + (size_t)w * h);
                for (auto& c : out.px) c |= 0xFF000000u;
            }
            SelectObject(dc, old);
            DeleteObject(bmp);
        }
        DeleteDC(dc);
    }
    DeleteEnhMetaFile(emf);
    return ok;
}

void Placeholder(Pixels& out) {
    out.w = 480;
    out.h = 360;
    out.px.assign((size_t)out.w * out.h, 0xFF2A2B30u);
}
}  // namespace

std::wstring MaxVersionText(int savedAs, int version) {
    if (savedAs <= 0) return L"3ds Max";
    wchar_t b[96];
    if (version > 0 && version != savedAs)
        swprintf(b, 96, T(L"3ds Max %d  (%d에서 저장)"), t3d::MaxYear(savedAs), t3d::MaxYear(version));
    else
        swprintf(b, 96, L"3ds Max %d", t3d::MaxYear(savedAs));
    return b;
}

int MaxFileVersion(const std::wstring& path, int* created) {
    File f(path);
    if (!f.ok()) return 0;
    t3d::Cfb c;
    c.rd = f.reader();
    if (!c.open()) return 0;
    std::vector<uint8_t> dsi;
    if (!c.read(u"\x05" u"DocumentSummaryInformation", dsi)) return 0;
    int v = t3d::MaxVersionField(dsi, "3ds Max Version: "), s = t3d::MaxVersionField(dsi, "Saved As Version: ");
    if (created) *created = v;
    return s ? s : v;
}

bool Load3DThumb(const std::wstring& path, Pixels& out, std::wstring& label, std::wstring& err) {
    File f(path);
    if (!f.ok()) { err = T(L"파일을 열 수 없습니다."); return false; }
    t3d::Reader rd = f.reader();
    if (HasExt(path, L".max")) {
        t3d::MaxInfo info;
        std::vector<uint8_t> wmf;
        bool ok = t3d::MaxThumbnail(rd, out, info, &wmf);
        if (!ok && !wmf.empty()) ok = PlayWmf(wmf, out);
        t3d::Cfb probe;
        probe.rd = rd;
        if (!ok && !probe.open()) { err = T(L"3ds Max 파일 구조를 읽지 못했습니다."); return false; }
        label = MaxVersionText(info.savedAs, info.version);
        if (!ok) { Placeholder(out); label += T(L"  ·  썸네일 없음"); }
        return true;
    }
    if (HasExt(path, L".blend")) {
        std::string ver;
        int r = t3d::BlendThumbnail(rd, out, ver);
        if (r < 0) { err = T(L"압축 저장된 .blend 파일은 미리보기를 지원하지 않습니다.\n(Blender: 파일 → 압축 끄고 저장)"); return false; }
        label = L"Blender" + (ver.empty() ? std::wstring() : L" " + Widen(ver));
        if (r == 0) {
            uint8_t h[7];
            if (!rd(0, h, 7) || memcmp(h, "BLENDER", 7) != 0) { err = T(L"Blender 파일 구조를 읽지 못했습니다."); return false; }
            Placeholder(out);
            label += T(L"  ·  썸네일 없음");
        }
        return true;
    }
    if (HasExt(path, L".skp")) {
        LARGE_INTEGER sz = {};
        GetFileSizeEx(f.h, &sz);
        std::vector<uint8_t> buf((size_t)std::min<LONGLONG>(sz.QuadPart, 8LL << 20));
        if (buf.empty() || !rd(0, buf.data(), buf.size())) { err = T(L"파일을 열 수 없습니다."); return false; }
        size_t off = 0;
        int major = 0;
        bool found = t3d::SkpLocate(buf, off, major);
        if (!found && buf.size() >= 4 && !(buf[0] == 0xFF && buf[1] == 0xFE)) { err = T(L"SketchUp 파일 구조를 읽지 못했습니다."); return false; }
        label = major ? L"SketchUp " + std::to_wstring(t3d::SkpYear(major)) : std::wstring(L"SketchUp");
        std::vector<BYTE> png;
        if (found) png.assign(buf.begin() + off, buf.end());
        if (!found || !DecodeBytes(png, out)) { Placeholder(out); label += T(L"  ·  썸네일 없음"); }
        return true;
    }
    err = T(L"지원하지 않는 형식이거나 열 수 없는 파일입니다.");
    return false;
}

// ---------------------------------------------------------------- open in 3ds Max
namespace {
struct MaxInstall { int major; std::wstring exe; };

bool ReadSz(HKEY k, const wchar_t* sub, const wchar_t* name, std::wstring& out) {
    wchar_t buf[1024];
    DWORD cb = sizeof buf, type = 0;
    if (RegGetValueW(k, sub, name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, &type, buf, &cb) != ERROR_SUCCESS) return false;
    out = buf;
    return !out.empty();
}
std::wstring ExeIn(std::wstring dir) {
    if (dir.empty()) return L"";
    if (dir.back() != L'\\') dir += L'\\';
    std::wstring exe = dir + L"3dsmax.exe";
    return GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES ? exe : L"";
}
std::vector<MaxInstall> FindMaxInstalls() {
    std::vector<MaxInstall> out;
    HKEY root;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Autodesk\\3dsMax", 0, KEY_READ | KEY_WOW64_64KEY, &root) == ERROR_SUCCESS) {
        wchar_t name[128];
        for (DWORD i = 0;; ++i) {
            DWORD n = 128;
            if (RegEnumKeyExW(root, i, name, &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            int major = _wtoi(name);
            if (major <= 0) continue;
            std::wstring dir, exe;
            if (ReadSz(root, name, L"Installdir", dir)) exe = ExeIn(dir);
            if (exe.empty()) {  // older layouts keep it one level deeper (e.g. "MAX-1:409")
                HKEY k;
                if (RegOpenKeyExW(root, name, 0, KEY_READ | KEY_WOW64_64KEY, &k) == ERROR_SUCCESS) {
                    wchar_t sub[128];
                    for (DWORD j = 0; exe.empty(); ++j) {
                        DWORD m = 128;
                        if (RegEnumKeyExW(k, j, sub, &m, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
                        if (ReadSz(k, sub, L"Installdir", dir)) exe = ExeIn(dir);
                    }
                    RegCloseKey(k);
                }
            }
            if (!exe.empty()) out.push_back({major, exe});
        }
        RegCloseKey(root);
    }
    if (out.empty()) {
        std::wstring exe;
        if (ReadSz(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\3dsmax.exe", nullptr, exe) &&
            GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES)
            out.push_back({0, exe});
    }
    std::sort(out.begin(), out.end(), [](const MaxInstall& a, const MaxInstall& b) { return a.major < b.major; });
    return out;
}
}  // namespace

// Returns false with a message when 3ds Max could not be started.
bool OpenIn3dsMax(HWND owner, const std::wstring& path, std::wstring& status) {
    int fileVer = MaxFileVersion(path, nullptr);
    auto installs = FindMaxInstalls();
    if (installs.empty()) {
        MessageBoxW(owner, T(L"이 PC에서 3ds Max를 찾지 못했습니다."), APP_NAME, MB_ICONINFORMATION | MB_TOPMOST);
        return false;
    }
    const MaxInstall* pick = nullptr;
    for (auto& m : installs) if (m.major == fileVer) pick = &m;                     // same version
    if (!pick) for (auto& m : installs) if (m.major > fileVer) { pick = &m; break; }  // the next newer one
    if (!pick) pick = &installs.back();
    if (fileVer > 0 && pick->major > 0 && pick->major < fileVer) {
        wchar_t b[300];
        swprintf(b, 300, T(L"이 파일은 3ds Max %d 형식입니다.\n설치된 3ds Max %d에서는 열리지 않을 수 있습니다.\n\n그래도 여시겠습니까?"),
                 t3d::MaxYear(fileVer), t3d::MaxYear(pick->major));
        if (MessageBoxW(owner, b, APP_NAME, MB_YESNO | MB_ICONWARNING | MB_TOPMOST) != IDYES) return false;
    }
    std::wstring dir = pick->exe.substr(0, pick->exe.find_last_of(L'\\'));
    std::wstring args = L"\"" + path + L"\"";
    HINSTANCE r = ShellExecuteW(owner, L"open", pick->exe.c_str(), args.c_str(), dir.c_str(), SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) {
        MessageBoxW(owner, T(L"3ds Max를 실행하지 못했습니다."), APP_NAME, MB_ICONERROR | MB_TOPMOST);
        return false;
    }
    wchar_t b[120];
    if (pick->major > 0) swprintf(b, 120, T(L"3ds Max %d 실행 중…"), t3d::MaxYear(pick->major));
    else swprintf(b, 120, L"%ls", T(L"3ds Max 실행 중…"));
    status = b;
    return true;
}
