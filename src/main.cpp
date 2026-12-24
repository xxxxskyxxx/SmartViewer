// Smart Viewer - frameless, transparent, always-on-top image viewer
// Each image is its own per-pixel-alpha layered window, so everything between
// images is truly transparent and shows the desktop / other apps.
#include "common.h"
#include <thread>
#include <map>
#include <mmsystem.h>
#include <dwmapi.h>
#include <shobjidl.h>
#include <urlmon.h>
#include "thumb3d_core.h"  // DibToPixels for clipboard bitmaps
#include "update_core.h"
#include <ctime>

// ---------------------------------------------------------------- constants
static const wchar_t* kHostClass = L"SmartViewerHostWnd";
static const wchar_t* kItemClass = L"SmartViewerImageWnd";
static const wchar_t* kMutexName = L"Local\\SmartViewer.SingleInstance.v1";
static const ULONG_PTR kCopyDataTag = 0x53564F50;  // 'SVOP'

enum : UINT {
    WM_APP_TRAY = WM_APP + 1,
    WM_APP_CHECKEXIT,
    WM_APP_OPENDIALOG,
    WM_APP_PASTE,
    WM_APP_PREFETCHED,
    WM_APP_VIDEOEVT,
    WM_APP_FRONT,
    WM_APP_UPDATE,
    WM_APP_UPDATEDL,
};
enum : UINT_PTR { TIMER_BATCH = 1, TIMER_HQ = 2, TIMER_UI = 3, TIMER_VIDEO = 4, TIMER_CLICK = 5, TIMER_TOAST = 6 };

enum : UINT {
    ID_HEADER = 100,
    ID_ADD,
    ID_Z25, ID_Z50, ID_Z75, ID_Z100, ID_Z150, ID_Z200, ID_Z300, ID_ZFIT, ID_ZIN, ID_ZOUT,
    ID_ROT_R, ID_ROT_L, ID_ROT_180, ID_FLIP_H, ID_FLIP_V, ID_ROT_RESET,
    ID_CONV_PNG, ID_CONV_JPG, ID_CONV_BMP, ID_CONV_TIFF, ID_CONV_GIF, ID_CONV_ICO, ID_CONV_CUSTOM,
    ID_TOPMOST, ID_OP100, ID_OP90, ID_OP75, ID_OP50, ID_OP30,
    ID_ARRANGE, ID_AUTOARRANGE, ID_REPLACE, ID_FRONT,
    ID_SESS_SAVE, ID_SESS_LOAD, ID_SESS_LAST, ID_SESS_FOLDER,
    ID_COPY, ID_OPENLOC, ID_DEFAULTAPP, ID_HELP, ID_COMPRESS, ID_PREV, ID_NEXT, ID_FIRST, ID_LAST, ID_FULL, ID_GZIN, ID_GZOUT, ID_KEYS_INFO,
    ID_MANUAL, ID_CREDIT, ID_LANG_KO, ID_LANG_EN, ID_RENAME, ID_AR_VERT, ID_AR_HORZ, ID_AR_GRID, ID_AR_TIDY, ID_PG_PREV, ID_PG_NEXT, ID_VEC_BG, ID_V_PLAY, ID_V_BACK, ID_V_FWD, ID_V_STEPB, ID_V_STEPF, ID_V_LOOP, ID_V_MUTE,
    ID_V_VOL100, ID_V_VOL75, ID_V_VOL50, ID_V_VOL25,
    ID_CLOSE, ID_CLOSE_ALL, ID_EXIT, ID_PRINT,
    ID_M_RESET, ID_M_FRONT, ID_M_SIDE, ID_M_TOP, ID_M_WIRE, ID_M_OPENMAX,
    ID_PASTE,
    ID_UPD_CHECK, ID_UPD_AUTO, ID_UPD_INSTALL,
    ID_SUB_ON, ID_SUB_OFF, ID_SUB_LOAD, ID_SUB_EARLY, ID_SUB_LATE, ID_SUB_RESET,
    ID_LAST_SEQUENTIAL,
    ID_RECENT_BASE = 300,  // .. +9
    ID_V_RATE_BASE = 400,  // .. +7
};
// Ranges must never overlap: an overlap made "종료" / "모두 닫기" act as playback-speed commands.
static_assert(ID_LAST_SEQUENTIAL <= ID_RECENT_BASE, "menu ids run into the recent-session range");
static_assert(ID_RECENT_BASE + 10 <= ID_V_RATE_BASE, "recent-session ids run into the speed range");

// ---------------------------------------------------------------- state
struct Settings {
    bool topmost = true;
    bool autoArrange = true;
    bool replaceOnOpen = false;
    int jpegQuality = 92;
    bool updateCheck = true;      // look for a new version once a day
    long long lastCheck = 0;      // time() of the last successful look
    std::vector<std::wstring> recent;
};

struct Item {
    HWND hwnd = nullptr;
    std::wstring path, fmt;
    ULONGLONG fileSize = 0;
    Pixels base;          // decoded + EXIF oriented
    int rot = 0;          // user rotation, quarter turns clockwise
    bool fh = false, fv = false;
    Pixels xf;            // base with user transform (only when non-identity)
    bool xfValid = false;
    double scale = 1.0;
    BYTE opacity = 255;
    int x = 0, y = 0, w = 1, h = 1;   // window rect (screen px)
    int ix = 0, iy = 0;               // virtual top-left of the whole zoomed image (screen px)
    int zw = 1, zh = 1;               // whole zoomed image size
    int offX = 0, offY = 0;           // window's offset inside the zoomed image (viewport)
    bool cropX = false, cropY = false;  // image larger than the screen -> window shows a viewport
    bool panning = false;
    POINT panStart{};
    int panIx = 0, panIy = 0;
    int folderIdx = -1, folderCount = 0;  // position among images in the same folder (lazy)
    Video* video = nullptr;           // non-null: this window plays a video
    SubTrack* subs = nullptr;         // subtitles of the video (auto-found next to it, or loaded)
    bool subsOn = true;
    VecDoc* vec = nullptr;            // non-null: AI / PDF page rendered at display resolution
    bool vecTransparent = true;       // vector background: transparent (AI default) or white (PDF default)
    bool userMuted = false;
    bool scrubbing = false, downOnControl = false;
    std::wstring toast;
    DWORD toastUntil = 0;
    bool full = false;                // full-screen view (Shift+F)
    RECT fullRc{};                    // monitor rect while full screen
    int sIx = 0, sIy = 0;             // geometry to restore after full screen
    double sScale = 1.0;
    std::wstring sPath;
    DWORD uiUntil = 0;                // full screen: info bar / cursor visible until this tick
    int scVW = 0, scVH = 0;           // full screen: cached visible region size
    Pixels preview;                   // compression preview (same size as XF)
    std::wstring previewLabel;
    Pixels scaled;                    // cached display pixels (w x h)
    bool scaledHQ = false;
    int scFW = 0, scFH = 0, scOX = -1, scOY = -1;
    HDC memDC = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ oldBmp = nullptr;
    uint32_t* bits = nullptr;
    int dibW = 0, dibH = 0;
    bool hover = false, hoverClose = false, hoverOpen = false;
    bool lDown = false, dragging = false, downOnClose = false, downOnOpen = false;
    bool orbiting = false;            // 3D model: left drag turns the view
    POINT orbitStart{};
    float orbitYaw = 0, orbitPitch = 0;
    bool hinted = false;              // 3D model: the "drag to turn" hint was shown
    POINT downPt{};
};

static HINSTANCE g_inst;
static HWND g_host;
static Settings g_set;
static std::vector<Item*> g_items;
static Item* g_audio = nullptr;   // the video whose sound is on
static int g_videoCount = 0;
static std::vector<std::wstring> g_pending;
static bool g_groupDrag = false;
// middle-button drag (Shift = every image on the board)
static bool g_mDrag = false;
static HWND g_mWnd = nullptr;
static POINT g_mStart{};
struct MDragOrig { HWND hwnd; int ix, iy; };
static std::vector<MDragOrig> g_mOrig;
static int g_modal = 0;
static NOTIFYICONDATAW g_nid;
static std::wstring g_dataDir;
static UINT g_msgTaskbarCreated = 0;

// ---------------------------------------------------------------- helpers
static std::wstring JoinPath(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    if (a.back() == L'\\' || a.back() == L'/') return a + b;
    return a + L"\\" + b;
}
static std::wstring FileNameOf(const std::wstring& p) { return PathFindFileNameW(p.c_str()); }
static std::wstring DirOf(const std::wstring& p) {
    size_t k = p.find_last_of(L"\\/");
    return k == std::wstring::npos ? L"" : p.substr(0, k);
}
static std::wstring StemOf(const std::wstring& p) {
    std::wstring n = FileNameOf(p);
    size_t k = n.find_last_of(L'.');
    return k == std::wstring::npos ? n : n.substr(0, k);
}
static std::wstring FullPath(const std::wstring& p) {
    wchar_t buf[4096];
    DWORD n = GetFullPathNameW(p.c_str(), 4096, buf, nullptr);
    return (n && n < 4096) ? std::wstring(buf) : p;
}
static bool IsDir(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
static bool FileExists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
static std::wstring SessionsDir() { return JoinPath(g_dataDir, L"Sessions"); }
static std::wstring LastSessionPath() { return JoinPath(g_dataDir, L"last.svs"); }
static std::wstring SettingsPath() { return JoinPath(g_dataDir, L"settings.ini"); }

static Item* FindItem(HWND h) {
    for (auto* it : g_items) if (it->hwnd == h) return it;
    return nullptr;
}
static int BW(const Item* it) { return it->video ? VideoW(it->video) : it->vec ? VecW(it->vec) : it->base.w; }
static int BH(const Item* it) { return it->video ? VideoH(it->video) : it->vec ? VecH(it->vec) : it->base.h; }
static int TW(const Item* it) { return (it->rot & 1) ? BH(it) : BW(it); }
static int TH(const Item* it) { return (it->rot & 1) ? BW(it) : BH(it); }
static int Sc(HWND h, int v) { return MulDiv(v, DpiOf(h), 96); }

static RECT WorkAreaAt(POINT pt) {
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    return mi.rcWork;
}
static RECT WorkAreaOf(HWND h) {
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    return mi.rcWork;
}
static int MonitorDpi(POINT pt) {
    typedef HRESULT(WINAPI * Fn)(HMONITOR, int, UINT*, UINT*);
    static Fn fn = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        HMODULE m = LoadLibraryW(L"shcore.dll");
        if (m) fn = (Fn)GetProcAddress(m, "GetDpiForMonitor");
    }
    if (fn) {
        UINT x = 96, y = 96;
        if (SUCCEEDED(fn(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), 0, &x, &y))) return (int)x;
    }
    return DpiOf(nullptr);
}

static void Notify(const std::wstring& title, const std::wstring& text, DWORD icon = NIIF_INFO) {
    if (!g_nid.hWnd) return;
    NOTIFYICONDATAW n = g_nid;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = icon;
    wcsncpy(n.szInfoTitle, title.c_str(), 63);
    n.szInfoTitle[63] = 0;
    wcsncpy(n.szInfo, text.c_str(), 255);
    n.szInfo[255] = 0;
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

static void UpdateTaskbarButton();
static void UpdateTrayTip() {
    UpdateTaskbarButton();
    if (!g_nid.hWnd) return;
    wchar_t tip[128];
    swprintf(tip, 128, T(L"Smart Viewer — 이미지 %d개"), (int)g_items.size());
    NOTIFYICONDATAW n = g_nid;
    n.uFlags = NIF_TIP;
    wcsncpy(n.szTip, tip, 127);
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

// ---------------------------------------------------------------- dark context menus
// Uses the (undocumented but stable since Windows 10 1809) uxtheme dark-mode entry points,
// the same ones Explorer / Notepad++ rely on. Falls back to normal menus on older systems.
typedef BOOL(WINAPI* AllowDarkModeForWindowFn)(HWND, BOOL);
static AllowDarkModeForWindowFn g_allowDarkWnd = nullptr;
static void InitDarkMenus() {
    typedef void(WINAPI * RtlGetNtVersionNumbersFn)(LPDWORD, LPDWORD, LPDWORD);
    auto ver = (RtlGetNtVersionNumbersFn)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetNtVersionNumbers");
    DWORD major = 0, minor = 0, build = 0;
    if (ver) ver(&major, &minor, &build);
    build &= ~0xF0000000u;
    if (major < 10 || build < 17763) return;
    HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!ux) return;
    typedef int(WINAPI * SetPreferredAppModeFn)(int);
    typedef void(WINAPI * FlushMenuThemesFn)();
    auto setMode = (SetPreferredAppModeFn)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    auto flush = (FlushMenuThemesFn)GetProcAddress(ux, MAKEINTRESOURCEA(136));
    g_allowDarkWnd = (AllowDarkModeForWindowFn)GetProcAddress(ux, MAKEINTRESOURCEA(133));
    if (setMode) setMode(2);  // ForceDark: dark gray menus regardless of the system theme
    if (flush) flush();
}
void ApplyDarkMode(HWND hwnd) {
    if (g_allowDarkWnd && hwnd) g_allowDarkWnd(hwnd, TRUE);
}

// ---------------------------------------------------------------- settings
static void EnsureUnicodeIni(const std::wstring& path) {
    if (FileExists(path)) return;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    const BYTE bom[2] = {0xFF, 0xFE};
    DWORD wr;
    WriteFile(h, bom, 2, &wr, nullptr);
    CloseHandle(h);
}
static void LoadSettings() {
    std::wstring ini = SettingsPath();
    const wchar_t* ip = ini.c_str();
    g_set.topmost = GetPrivateProfileIntW(L"View", L"Topmost", 1, ip) != 0;
    g_set.autoArrange = GetPrivateProfileIntW(L"View", L"AutoArrange", 1, ip) != 0;
    g_set.replaceOnOpen = GetPrivateProfileIntW(L"View", L"ReplaceOnOpen", 0, ip) != 0;
    g_set.jpegQuality = GetPrivateProfileIntW(L"Export", L"JpegQuality", 92, ip);
    g_set.updateCheck = GetPrivateProfileIntW(L"Update", L"AutoCheck", 1, ip) != 0;
    {
        wchar_t lc[32] = {};
        GetPrivateProfileStringW(L"Update", L"LastCheck", L"0", lc, 32, ip);
        g_set.lastCheck = _wtoi64(lc);
    }
    int lang = (int)GetPrivateProfileIntW(L"View", L"Lang", -1, ip);
    if (lang < 0) lang = (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_KOREAN) ? 0 : 1;  // first run: follow Windows
    g_lang = lang == 1 ? 1 : 0;
    g_set.recent.clear();
    for (int i = 0; i < 8; ++i) {
        wchar_t key[16], buf[2048] = {};
        swprintf(key, 16, L"R%d", i);
        GetPrivateProfileStringW(L"Recent", key, L"", buf, 2048, ip);
        if (buf[0]) g_set.recent.push_back(buf);
    }
}
static void SaveSettings() {
    std::wstring ini = SettingsPath();
    EnsureUnicodeIni(ini);
    const wchar_t* ip = ini.c_str();
    WritePrivateProfileStringW(L"View", L"Topmost", g_set.topmost ? L"1" : L"0", ip);
    WritePrivateProfileStringW(L"View", L"AutoArrange", g_set.autoArrange ? L"1" : L"0", ip);
    WritePrivateProfileStringW(L"View", L"ReplaceOnOpen", g_set.replaceOnOpen ? L"1" : L"0", ip);
    wchar_t q[16];
    swprintf(q, 16, L"%d", g_set.jpegQuality);
    WritePrivateProfileStringW(L"Export", L"JpegQuality", q, ip);
    WritePrivateProfileStringW(L"Update", L"AutoCheck", g_set.updateCheck ? L"1" : L"0", ip);
    WritePrivateProfileStringW(L"Update", L"LastCheck", std::to_wstring(g_set.lastCheck).c_str(), ip);
    WritePrivateProfileStringW(L"View", L"Lang", g_lang == 1 ? L"1" : L"0", ip);
    WritePrivateProfileStringW(L"Recent", nullptr, nullptr, ip);
    for (size_t i = 0; i < g_set.recent.size() && i < 8; ++i) {
        wchar_t key[16];
        swprintf(key, 16, L"R%d", (int)i);
        WritePrivateProfileStringW(L"Recent", key, g_set.recent[i].c_str(), ip);
    }
}
static void AddRecent(const std::wstring& p) {
    if (_wcsicmp(p.c_str(), LastSessionPath().c_str()) == 0) return;
    auto& r = g_set.recent;
    r.erase(std::remove_if(r.begin(), r.end(), [&](const std::wstring& s) { return _wcsicmp(s.c_str(), p.c_str()) == 0; }), r.end());
    r.insert(r.begin(), p);
    if (r.size() > 8) r.resize(8);
    SaveSettings();
}

// ---------------------------------------------------------------- drawing primitives (premultiplied BGRA)
static inline void BlendPx(uint32_t& d, uint32_t rgb, float a) {
    if (a <= 0.f) return;
    if (a > 1.f) a = 1.f;
    uint32_t sa = (uint32_t)(a * 255.f + 0.5f);
    uint32_t sr = (((rgb >> 16) & 0xFF) * sa + 127) / 255;
    uint32_t sg = (((rgb >> 8) & 0xFF) * sa + 127) / 255;
    uint32_t sb = ((rgb & 0xFF) * sa + 127) / 255;
    uint32_t inv = 255 - sa;
    uint32_t da = d >> 24, dr = (d >> 16) & 0xFF, dg = (d >> 8) & 0xFF, db = d & 0xFF;
    uint32_t oa = sa + (da * inv + 127) / 255;
    uint32_t orr = sr + (dr * inv + 127) / 255;
    uint32_t og = sg + (dg * inv + 127) / 255;
    uint32_t ob = sb + (db * inv + 127) / 255;
    d = (std::min(oa, 255u) << 24) | (std::min(orr, 255u) << 16) | (std::min(og, 255u) << 8) | std::min(ob, 255u);
}

static void FillRoundRect(uint32_t* buf, int W, int H, float x0, float y0, float x1, float y1, float r, uint32_t rgb, float alpha) {
    int ix0 = std::max(0, (int)std::floor(x0)), iy0 = std::max(0, (int)std::floor(y0));
    int ix1 = std::min(W, (int)std::ceil(x1)), iy1 = std::min(H, (int)std::ceil(y1));
    for (int y = iy0; y < iy1; ++y) {
        float py = y + 0.5f;
        for (int x = ix0; x < ix1; ++x) {
            float px = x + 0.5f;
            float dx = std::max(std::max(x0 + r - px, px - (x1 - r)), 0.f);
            float dy = std::max(std::max(y0 + r - py, py - (y1 - r)), 0.f);
            float d = std::sqrt(dx * dx + dy * dy) - r;
            float edge = std::max(std::max(x0 - px, px - x1), std::max(y0 - py, py - y1));
            float dist = (dx > 0 && dy > 0) ? d : edge;
            float cov = std::min(1.f, std::max(0.f, 0.5f - dist));
            if (cov > 0) BlendPx(buf[(size_t)y * W + x], rgb, cov * alpha);
        }
    }
}

static void DrawLine(uint32_t* buf, int W, int H, float ax, float ay, float bx, float by, float thick, uint32_t rgb, float alpha) {
    float minx = std::min(ax, bx) - thick, maxx = std::max(ax, bx) + thick;
    float miny = std::min(ay, by) - thick, maxy = std::max(ay, by) + thick;
    float vx = bx - ax, vy = by - ay, len2 = vx * vx + vy * vy;
    for (int y = std::max(0, (int)miny); y < std::min(H, (int)maxy + 1); ++y)
        for (int x = std::max(0, (int)minx); x < std::min(W, (int)maxx + 1); ++x) {
            float px = x + 0.5f - ax, py = y + 0.5f - ay;
            float t = len2 > 0 ? std::max(0.f, std::min(1.f, (px * vx + py * vy) / len2)) : 0.f;
            float qx = px - t * vx, qy = py - t * vy;
            float d = std::sqrt(qx * qx + qy * qy) - thick / 2;
            float cov = std::min(1.f, std::max(0.f, 0.5f - d));
            if (cov > 0) BlendPx(buf[(size_t)y * W + x], rgb, cov * alpha);
        }
}

// Render text into a coverage mask using GDI (grayscale AA)
struct TextMask { int w = 0, h = 0; std::vector<uint8_t> a; };
static TextMask MakeText(const std::wstring& text, int px, bool bold) {
    TextMask m;
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT f = CreateFontW(-px, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                          ANTIALIASED_QUALITY, 0, L"Malgun Gothic");
    HGDIOBJ of = SelectObject(dc, f);
    SIZE sz{};
    GetTextExtentPoint32W(dc, text.c_str(), (int)text.size(), &sz);
    m.w = std::max(1L, sz.cx + 2);
    m.h = std::max(1L, sz.cy);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = m.w;
    bi.bmiHeader.biHeight = -m.h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bmp) {
        HGDIOBJ ob = SelectObject(dc, bmp);
        memset(bits, 0, (size_t)m.w * m.h * 4);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        TextOutW(dc, 1, 0, text.c_str(), (int)text.size());
        GdiFlush();
        m.a.resize((size_t)m.w * m.h);
        const uint32_t* p = (const uint32_t*)bits;
        for (size_t i = 0; i < m.a.size(); ++i) {
            uint32_t c = p[i];
            m.a[i] = (uint8_t)std::max(std::max((c >> 16) & 0xFF, (c >> 8) & 0xFF), c & 0xFF);
        }
        SelectObject(dc, ob);
        DeleteObject(bmp);
    }
    SelectObject(dc, of);
    DeleteObject(f);
    DeleteDC(dc);
    return m;
}
static void BlitText(uint32_t* buf, int W, int H, const TextMask& m, int x, int y, uint32_t rgb) {
    for (int j = 0; j < m.h; ++j) {
        int yy = y + j;
        if (yy < 0 || yy >= H) continue;
        for (int i = 0; i < m.w; ++i) {
            int xx = x + i;
            if (xx < 0 || xx >= W) continue;
            uint8_t a = m.a[(size_t)j * m.w + i];
            if (a) BlendPx(buf[(size_t)yy * W + xx], rgb, a / 255.f);
        }
    }
}

// ---------------------------------------------------------------- rendering
static const Pixels& XF(Item* it) {
    if (it->rot == 0 && !it->fh && !it->fv) return it->base;
    if (!it->xfValid) {
        TransformPixels(it->base, it->xf, it->rot, it->fh, it->fv);
        it->xfValid = true;
    }
    return it->xf;
}
static void InvalidateScaled(Item* it) {
    it->scaled = Pixels();
    it->scaledHQ = false;
    it->scFW = it->scFH = 0;
    it->scOX = it->scOY = -1;
}
static void InvalidateXf(Item* it) {
    it->xfValid = false;
    it->xf = Pixels();
    InvalidateScaled(it);
}
static bool IsCropped(const Item* it) { return it->cropX || it->cropY; }
static bool IsNative(Item* it) { return !it->full && !it->vec && !IsCropped(it) && it->zw == TW(it) && it->zh == TH(it); }

static void CloseButtonGeom(Item* it, float& cx, float& cy, float& r) {
    float s = DpiOf(it->hwnd) / 96.f;
    r = 11.f * s;
    float pad = 8.f * s;
    cx = it->w - pad - r;
    cy = pad + r;
}
static bool ShowOverlay(Item* it) {
    return !it->full && it->hover && it->w >= Sc(it->hwnd, 44) && it->h >= Sc(it->hwnd, 44);
}

static std::wstring PctText(double s) {
    wchar_t b[32];
    double p = s * 100.0;
    if (p < 10 && std::fabs(p - std::round(p)) > 0.05) swprintf(b, 32, L"%.1f%%", p);
    else swprintf(b, 32, L"%d%%", (int)std::lround(p));
    return b;
}

static void Present(Item* it) {
    if (!it->dib) return;
    HDC screen = GetDC(nullptr);
    POINT dst = {it->x, it->y};
    SIZE sz = {it->w, it->h};
    POINT src = {0, 0};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, it->opacity, AC_SRC_ALPHA};
    UpdateLayeredWindow(it->hwnd, screen, &dst, &sz, it->memDC, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(nullptr, screen);
}

static bool EnsureDib(Item* it) {
    if (!it->memDC) it->memDC = CreateCompatibleDC(nullptr);
    if (!it->dib || it->dibW != it->w || it->dibH != it->h) {
        if (it->dib) { SelectObject(it->memDC, it->oldBmp); DeleteObject(it->dib); it->dib = nullptr; }
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = it->w;
        bi.bmiHeader.biHeight = -it->h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        it->dib = CreateDIBSection(it->memDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!it->dib) return false;
        it->bits = (uint32_t*)bits;
        it->dibW = it->w;
        it->dibH = it->h;
        it->oldBmp = SelectObject(it->memDC, it->dib);
    }
    return true;
}

static std::wstring PosText(Item* it) {
    std::wstring s;
    wchar_t b[48];
    if (it->vec && VecPageCount(it->vec) > 1) { swprintf(b, 48, L"  ·  p %d/%d", VecPage(it->vec) + 1, VecPageCount(it->vec)); s += b; }
    if (it->folderCount > 1 && it->folderIdx >= 0) { swprintf(b, 48, L"  ·  ◀ %d/%d ▶", it->folderIdx + 1, it->folderCount); s += b; }
    return s;
}

static std::wstring FmtTime(double t) {
    if (!(t >= 0)) t = 0;
    long s = (long)t;
    wchar_t b[32];
    if (s >= 3600) swprintf(b, 32, L"%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
    else swprintf(b, 32, L"%ld:%02ld", s / 60, s % 60);
    return b;
}

// Video frame for the region (zx, zy, vw, vh) of the zoomed, rotated/flipped picture.
static bool GrabVideoRegion(Item* it, int zx, int zy, int vw, int vh, Pixels& out, bool fast = false) {
    if (vw <= 0 || vh <= 0) return false;
    double u0 = (double)zx / it->zw, u1 = (double)(zx + vw) / it->zw;
    double v0 = (double)zy / it->zh, v1 = (double)(zy + vh) / it->zh;
    if (it->fh) { double a = 1 - u1, b = 1 - u0; u0 = a; u1 = b; }
    if (it->fv) { double a = 1 - v1, b = 1 - v0; v0 = a; v1 = b; }
    auto inv = [&](double u, double v, double& x, double& y) {
        switch (it->rot) {
            case 0: x = u; y = v; break;
            case 1: x = v; y = 1 - u; break;
            case 2: x = 1 - u; y = 1 - v; break;
            default: x = 1 - v; y = u; break;
        }
    };
    double ax, ay, bx, by;
    inv(u0, v0, ax, ay);
    inv(u1, v1, bx, by);
    int dw = (it->rot & 1) ? vh : vw, dh = (it->rot & 1) ? vw : vh;
    Pixels p;
    bool got = it->video ? VideoGrab(it->video, std::min(ax, bx), std::min(ay, by), std::max(ax, bx), std::max(ay, by), dw, dh, p)
                         : VecRender(it->vec, std::min(ax, bx), std::min(ay, by), std::max(ax, bx), std::max(ay, by), dw, dh,
                                     it->vecTransparent, fast, p);
    if (!got) {
        if (out.w == vw && out.h == vh) return true;  // keep the last frame
        out.w = vw; out.h = vh;
        out.px.assign((size_t)vw * vh, it->video ? 0xFF16161Cu : 0xFFFFFFFFu);  // placeholder
        return true;
    }
    if (it->rot || it->fh || it->fv) TransformPixels(p, out, it->rot, it->fh, it->fv);
    else out = std::move(p);
    return true;
}

// Vector page rendered at w x h in the current (rotated/flipped) orientation.
static bool VecRenderFullT(Item* it, int w, int h, Pixels& out) {
    if (!it->vec || w <= 0 || h <= 0) return false;
    int uw = (it->rot & 1) ? h : w, uh = (it->rot & 1) ? w : h;
    Pixels p;
    if (!VecRender(it->vec, 0, 0, 1, 1, uw, uh, it->vecTransparent, false, p)) return false;
    if (it->rot || it->fh || it->fv) TransformPixels(p, out, it->rot, it->fh, it->fv);
    else out = std::move(p);
    return true;
}

// Full-resolution pixels of what this window shows (current frame for videos, page for AI/PDF).
static const Pixels& SourcePixels(Item* it) {
    if (it->vec) {
        if (!it->xfValid || it->xf.empty()) { it->xf = Pixels(); VecRenderFullT(it, TW(it), TH(it), it->xf); it->xfValid = true; }
        return it->xf;
    }
    if (!it->video) return XF(it);
    Pixels p;
    it->xf = Pixels();
    if (VideoGrab(it->video, 0, 0, 1, 1, BW(it), BH(it), p)) {
        if (it->rot || it->fh || it->fv) TransformPixels(p, it->xf, it->rot, it->fh, it->fv);
        else it->xf = std::move(p);
    }
    return it->xf;
}

static void FillTriangle(uint32_t* buf, int W, int H, float x0, float y0, float x1, float y1, float x2, float y2, uint32_t rgb, float alpha) {
    int minx = std::max(0, (int)std::floor(std::min({x0, x1, x2}))), maxx = std::min(W - 1, (int)std::ceil(std::max({x0, x1, x2})));
    int miny = std::max(0, (int)std::floor(std::min({y0, y1, y2}))), maxy = std::min(H - 1, (int)std::ceil(std::max({y0, y1, y2})));
    auto edge = [](float ax, float ay, float bx, float by, float px, float py) { return (bx - ax) * (py - ay) - (by - ay) * (px - ax); };
    float area = edge(x0, y0, x1, y1, x2, y2);
    if (std::fabs(area) < 1e-3f) return;
    for (int y = miny; y <= maxy; ++y)
        for (int x = minx; x <= maxx; ++x) {
            int hits = 0;
            for (int sy = 0; sy < 3; ++sy)
                for (int sx = 0; sx < 3; ++sx) {
                    float px = x + (sx + 0.5f) / 3, py = y + (sy + 0.5f) / 3;
                    float w0 = edge(x1, y1, x2, y2, px, py), w1 = edge(x2, y2, x0, y0, px, py), w2 = edge(x0, y0, x1, y1, px, py);
                    if (area > 0 ? (w0 >= 0 && w1 >= 0 && w2 >= 0) : (w0 <= 0 && w1 <= 0 && w2 <= 0)) ++hits;
                }
            if (hits) BlendPx(buf[(size_t)y * W + x], rgb, alpha * hits / 9.f);
        }
}

struct BarGeom {
    bool show = false;
    int top = 0, h = 0;
    float playCx = 0, playCy = 0, playR = 0;
    float trackX0 = 0, trackX1 = 0, trackY = 0;
    int textX = 0;
};
static BarGeom GetBarGeom(Item* it) {
    BarGeom g;
    if (!it->video) return g;
    float sc = DpiOf(it->hwnd) / 96.f;
    const int W = it->w, H = it->h;
    if (W < (int)(170 * sc) || H < (int)(90 * sc)) return g;
    bool vis = it->scrubbing || (it->full ? GetTickCount() < it->uiUntil : it->hover);
    if (!vis) return g;
    g.show = true;
    g.h = (int)(40 * sc);
    g.top = H - g.h - (it->full ? (int)(18 * sc) : 0);
    g.playR = 11 * sc;
    g.playCx = 12 * sc + g.playR;
    g.playCy = g.top + g.h / 2.f;
    float textW = (VideoDuration(it->video) >= 3600 ? 132 : 92) * sc;
    g.textX = (int)(W - 12 * sc - textW);
    g.trackX0 = g.playCx + g.playR + 12 * sc;
    g.trackX1 = g.textX - 10 * sc;
    g.trackY = g.playCy;
    return g;
}

static void DrawVideoBar(Item* it, uint32_t* d, const BarGeom& g) {
    if (!g.show) return;
    const int W = it->w, H = it->h;
    float sc = DpiOf(it->hwnd) / 96.f;
    FillRoundRect(d, W, H, it->full ? 12 * sc : 0, (float)g.top, it->full ? W - 12 * sc : (float)W, (float)(g.top + g.h),
                  it->full ? 10 * sc : 0, 0x0E0E14, 0.68f);
    // play / pause
    float cx = g.playCx, cy = g.playCy, r = g.playR;
    FillRoundRect(d, W, H, cx - r, cy - r, cx + r, cy + r, r, 0xFFFFFF, 0.16f);
    if (VideoPaused(it->video)) {
        FillTriangle(d, W, H, cx - r * 0.32f, cy - r * 0.48f, cx - r * 0.32f, cy + r * 0.48f, cx + r * 0.52f, cy, 0xFFFFFF, 1.f);
    } else {
        FillRoundRect(d, W, H, cx - r * 0.42f, cy - r * 0.45f, cx - r * 0.12f, cy + r * 0.45f, 1.5f * sc, 0xFFFFFF, 1.f);
        FillRoundRect(d, W, H, cx + r * 0.12f, cy - r * 0.45f, cx + r * 0.42f, cy + r * 0.45f, 1.5f * sc, 0xFFFFFF, 1.f);
    }
    // progress
    double dur = VideoDuration(it->video), t = VideoTime(it->video);
    double frac = dur > 0 ? std::max(0.0, std::min(1.0, t / dur)) : 0.0;
    float th = (it->scrubbing ? 5.f : 4.f) * sc;
    FillRoundRect(d, W, H, g.trackX0, g.trackY - th / 2, g.trackX1, g.trackY + th / 2, th / 2, 0xFFFFFF, 0.28f);
    float px = g.trackX0 + (float)frac * (g.trackX1 - g.trackX0);
    FillRoundRect(d, W, H, g.trackX0, g.trackY - th / 2, px, g.trackY + th / 2, th / 2, 0x6F86FF, 1.f);
    float kr = 6.f * sc;
    FillRoundRect(d, W, H, px - kr, g.trackY - kr, px + kr, g.trackY + kr, kr, 0xFFFFFF, 1.f);
    // time
    std::wstring txt = FmtTime(t) + L" / " + FmtTime(dur);
    TextMask tm = MakeText(txt, (int)std::lround(12 * sc), false);
    BlitText(d, W, H, tm, g.textX, (int)(g.playCy - tm.h / 2.f), 0xFFFFFF);
}

// 3D scene files (.max / .blend / .skp): version badge in the bottom-right corner, "open in 3ds Max" above it
struct Thumb3DUi {
    bool show = false, button = false;
    int bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;  // version badge
    int ox0 = 0, oy0 = 0, ox1 = 0, oy1 = 0;  // open button
};
static Thumb3DUi GetThumb3DUi(Item* it) {
    Thumb3DUi u;
    if (it->video || it->vec || !Is3DThumbExt(it->path) || !it->previewLabel.empty()) return u;
    float sc = DpiOf(it->hwnd) / 96.f;
    const int W = it->w, H = it->h;
    if (W < (int)(120 * sc) || H < (int)(60 * sc)) return u;
    u.show = true;
    TextMask tb = MakeText(it->fmt, (int)std::lround(11 * sc), false);
    int padx = (int)(7 * sc), pady = (int)(3 * sc);
    int margin = it->full ? (int)(16 * sc) : 0;
    u.bx1 = W - margin;
    u.by1 = H - margin;
    u.bx0 = u.bx1 - tb.w - 2 * padx;
    u.by0 = u.by1 - tb.h - 2 * pady;
    if (IsMaxFile(it->path) && H >= (int)(90 * sc)) {
        TextMask to = MakeText(T(L"3ds Max로 열기"), (int)std::lround(12 * sc), true);
        int opx = (int)(12 * sc), opy = (int)(5 * sc);
        u.button = true;
        u.ox1 = W - margin - (int)(8 * sc);
        u.oy1 = u.by0 - (int)(7 * sc);
        u.ox0 = u.ox1 - to.w - 2 * opx;
        u.oy0 = u.oy1 - to.h - 2 * opy;
        if (u.ox0 < 0) u.button = false;
    }
    return u;
}
static bool InOpenButton(Item* it, int mx, int my) {
    Thumb3DUi u = GetThumb3DUi(it);
    return u.button && mx >= u.ox0 && mx < u.ox1 && my >= u.oy0 && my < u.oy1;
}
static void DrawThumb3DUi(Item* it, uint32_t* d) {
    Thumb3DUi u = GetThumb3DUi(it);
    if (!u.show) return;
    const int W = it->w, H = it->h;
    float sc = DpiOf(it->hwnd) / 96.f;
    FillRoundRect(d, W, H, (float)u.bx0, (float)u.by0, (float)u.bx1, (float)u.by1, it->full ? 3 * sc : 0, 0x000000, 0.86f);
    TextMask tb = MakeText(it->fmt, (int)std::lround(11 * sc), false);
    BlitText(d, W, H, tb, u.bx0 + (u.bx1 - u.bx0 - tb.w) / 2, u.by0 + (u.by1 - u.by0 - tb.h) / 2, 0xE8E8EE);
    if (!u.button) return;
    FillRoundRect(d, W, H, (float)u.ox0, (float)u.oy0, (float)u.ox1, (float)u.oy1, (u.oy1 - u.oy0) / 2.f,
                  it->hoverOpen ? 0x3D7BFF : 0x1F5FE0, it->hoverOpen ? 1.f : 0.92f);
    TextMask to = MakeText(T(L"3ds Max로 열기"), (int)std::lround(12 * sc), true);
    BlitText(d, W, H, to, u.ox0 + (u.ox1 - u.ox0 - to.w) / 2, u.oy0 + (u.oy1 - u.oy0 - to.h) / 2, 0xFFFFFF);
}

// ---------------------------------------------------------------- subtitles on the video
static int TextWidth(const std::wstring& s, int px, bool bold) {
    static HDC dc = CreateCompatibleDC(nullptr);
    static HFONT font = nullptr;
    static int fontPx = 0;
    static bool fontBold = false;
    if (!font || fontPx != px || fontBold != bold) {
        HFONT f = CreateFontW(-px, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0,
                              L"Malgun Gothic");
        SelectObject(dc, f);
        if (font) DeleteObject(font);
        font = f;
        fontPx = px;
        fontBold = bold;
    }
    SIZE sz{};
    GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &sz);
    return sz.cx + 2;
}
// word wrap (falls back to character breaks for long runs without spaces)
static std::vector<std::wstring> WrapText(const std::wstring& text, int px, bool bold, int maxW) {
    std::vector<std::wstring> out;
    size_t a = 0;
    while (a <= text.size()) {
        size_t b = text.find(L'\n', a);
        if (b == std::wstring::npos) b = text.size();
        std::wstring line = text.substr(a, b - a);
        a = b + 1;
        while (!line.empty()) {
            if (TextWidth(line, px, bold) <= maxW) { out.push_back(line); break; }
            size_t cut = line.size();
            while (cut > 1 && TextWidth(line.substr(0, cut), px, bold) > maxW) --cut;  // longest prefix that fits
            size_t sp = line.rfind(L' ', cut);
            if (sp != std::wstring::npos && sp > 0 && cut < line.size()) cut = sp;
            out.push_back(line.substr(0, cut));
            line = line.substr(cut);
            while (!line.empty() && line[0] == L' ') line.erase(0, 1);
        }
    }
    return out;
}
struct SubCache {
    std::wstring key;
    int px = 0, maxW = 0, r = 0;
    std::vector<TextMask> fill, edge;  // per line: the letters and their dilated outline
};
static std::map<HWND, SubCache> g_subCache;

static void DrawSubtitles(Item* it, uint32_t* d, int bottom, int areaH, const BarGeom& bar) {
    if (!it->video || !it->subs || !it->subsOn) return;
    std::wstring text = SubTextAt(it->subs, VideoTime(it->video));
    if (text.empty()) return;
    const int W = it->w, H = it->h;
    float sc = DpiOf(it->hwnd) / 96.f;
    int px = std::max((int)(13 * sc), std::min((int)(46 * sc), (int)(areaH * 0.052)));
    int maxW = std::max(40, (int)(W * 0.9));
    SubCache& c = g_subCache[it->hwnd];
    if (c.key != text || c.px != px || c.maxW != maxW) {
        c.key = text;
        c.px = px;
        c.maxW = maxW;
        c.r = std::max(1, px / 13);
        c.fill.clear();
        c.edge.clear();
        for (auto& line : WrapText(text, px, true, maxW)) {
            TextMask m = MakeText(line, px, true);
            TextMask e;
            e.w = m.w + 2 * c.r;
            e.h = m.h + 2 * c.r;
            e.a.assign((size_t)e.w * e.h, 0);
            for (int y = 0; y < m.h; ++y)
                for (int x = 0; x < m.w; ++x) {
                    uint8_t v = m.a[(size_t)y * m.w + x];
                    if (!v) continue;
                    for (int dy = -c.r; dy <= c.r; ++dy)
                        for (int dx = -c.r; dx <= c.r; ++dx) {
                            if (dx * dx + dy * dy > c.r * c.r + 1) continue;
                            uint8_t& t = e.a[(size_t)(y + dy + c.r) * e.w + (x + dx + c.r)];
                            if (v > t) t = v;
                        }
                }
            c.fill.push_back(std::move(m));
            c.edge.push_back(std::move(e));
        }
    }
    int total = 0;
    for (auto& m : c.fill) total += m.h;
    int y1 = bottom - std::max((int)(10 * sc), (int)(areaH * 0.05));
    if (bar.show) y1 = std::min(y1, bar.top - (int)(8 * sc));
    int y = std::max(0, y1 - total);
    for (size_t i = 0; i < c.fill.size(); ++i) {
        const TextMask& m = c.fill[i];
        int x = (W - m.w) / 2;
        BlitText(d, W, H, c.edge[i], x - c.r, y - c.r, 0x000000);
        BlitText(d, W, H, m, x, y, 0xFFFFFF);
        y += m.h;
    }
}

static void DrawToast(Item* it, uint32_t* d) {
    if (it->toast.empty() || GetTickCount() >= it->toastUntil) return;
    const int W = it->w, H = it->h;
    float sc = DpiOf(it->hwnd) / 96.f;
    TextMask tm = MakeText(it->toast, (int)std::lround(15 * sc), true);
    int padx = (int)(16 * sc), pady = (int)(8 * sc);
    int pw = tm.w + 2 * padx, ph = tm.h + 2 * pady;
    if (pw > W || ph > H) return;
    int x0 = (W - pw) / 2, y0 = (H - ph) / 2;
    FillRoundRect(d, W, H, (float)x0, (float)y0, (float)(x0 + pw), (float)(y0 + ph), ph / 2.f, 0x0E0E14, 0.74f);
    BlitText(d, W, H, tm, x0 + padx, y0 + pady, 0xFFFFFF);
}

static void DrawInfoPill(Item* it, uint32_t* d, const std::wstring& text, bool bottomCenter, int bottomInset = 0) {
    const int W = it->w, H = it->h;
    float sc = DpiOf(it->hwnd) / 96.f;
    int fontPx = (int)std::lround((bottomCenter ? 13 : 12) * sc);
    TextMask tm = MakeText(text, fontPx, false);
    int padx = (int)(12 * sc), pady = (int)(5 * sc);
    int pw = tm.w + 2 * padx, ph = tm.h + 2 * pady;
    int px0 = bottomCenter ? (W - pw) / 2 : (int)(8 * sc);
    int py1 = H - bottomInset - (int)((bottomCenter ? 28 : 8) * sc);
    int py0 = py1 - ph;
    FillRoundRect(d, W, H, (float)px0, (float)py0, (float)(px0 + pw), (float)py1, ph / 2.f,
                  it->previewLabel.empty() ? 0x101018 : 0x2B3FC8, 0.78f);
    BlitText(d, W, H, tm, px0 + padx, py0 + pady, 0xFFFFFF);
}

// Full screen: black backdrop over the whole monitor, image centered (or panned when larger).
static double FullFitScale(Item* it);
static void RenderFull(Item* it, bool hq) {
    static const Pixels kEmpty;
    const bool vecLive = it->vec && it->preview.empty();
    const Pixels& src = (it->video || vecLive) ? kEmpty : (it->preview.empty() ? XF(it) : it->preview);
    const int W = it->w, H = it->h;
    const int ox = it->ix - it->x, oy = it->iy - it->y;   // image origin inside the window
    const int dx0 = std::max(0, ox), dy0 = std::max(0, oy);
    const int dx1 = std::min(W, ox + it->zw), dy1 = std::min(H, oy + it->zh);
    const int vw = dx1 - dx0, vh = dy1 - dy0;
    const int sx = dx0 - ox, sy = dy0 - oy;
    if (vw > 0 && vh > 0 && it->video) {
        GrabVideoRegion(it, sx, sy, vw, vh, it->scaled);
    } else if (vw > 0 && vh > 0 && vecLive) {
        bool stale = it->scaled.w != vw || it->scaled.h != vh || it->scFW != it->zw || it->scFH != it->zh ||
                     it->scOX != sx || it->scOY != sy || it->scVW != vw || it->scVH != vh;
        if (stale || (hq && !it->scaledHQ)) {
            GrabVideoRegion(it, sx, sy, vw, vh, it->scaled, !hq);
            it->scaledHQ = hq;
            it->scFW = it->zw; it->scFH = it->zh; it->scOX = sx; it->scOY = sy; it->scVW = vw; it->scVH = vh;
        }
    } else if (vw > 0 && vh > 0) {
        bool stale = it->scaled.w != vw || it->scaled.h != vh || it->scFW != it->zw || it->scFH != it->zh ||
                     it->scOX != sx || it->scOY != sy || it->scVW != vw || it->scVH != vh;
        if (stale || (hq && !it->scaledHQ)) {
            int mode = 4;
            if (!hq) mode = ((size_t)src.w * src.h > 3000000 || IsCropped(it)) ? 0 : 3;
            if (it->scale >= 3.0 && std::fabs(it->scale - FullFitScale(it)) > 0.004) mode = 0;  // smooth when just filling the screen
            if (!ScaleRegion(src, it->zw, it->zh, sx, sy, vw, vh, it->scaled, mode)) return;
            it->scaledHQ = hq || mode == 0;
            it->scFW = it->zw; it->scFH = it->zh; it->scOX = sx; it->scOY = sy; it->scVW = vw; it->scVH = vh;
        }
    }
    if (!EnsureDib(it)) return;
    GdiFlush();
    uint32_t* d = it->bits;
    std::fill(d, d + (size_t)W * H, 0xFF000000u);
    if (vw > 0 && vh > 0 && it->scaled.w == vw && it->scaled.h == vh) {
        for (int y = 0; y < vh; ++y) {
            const uint32_t* srow = &it->scaled.px[(size_t)y * vw];
            uint32_t* drow = d + (size_t)(dy0 + y) * W + dx0;
            for (int x = 0; x < vw; ++x) drow[x] = srow[x] | 0xFF000000u;  // premultiplied over black
        }
    }
    BarGeom bar = GetBarGeom(it);
    if (vw > 0 && vh > 0) DrawSubtitles(it, d, dy1, vh, bar);
    DrawVideoBar(it, d, bar);
    if (!it->previewLabel.empty() || GetTickCount() < it->uiUntil) {
        std::wstring t = it->previewLabel.empty() ? FileNameOf(it->path) : it->previewLabel;
        wchar_t meta[160];
        std::wstring posTxt = PosText(it);
        swprintf(meta, 160, T(L"  ·  %d×%d  ·  %ls%ls  ·  Esc / Shift+F: 전체 화면 종료"), TW(it), TH(it),
                 PctText(it->scale).c_str(), posTxt.c_str());
        DrawInfoPill(it, d, t + meta, true, bar.show ? H - bar.top - (int)(14 * DpiOf(it->hwnd) / 96.f) : 0);
    }
    DrawThumb3DUi(it, d);
    DrawToast(it, d);
    Present(it);
}

static void Render(Item* it, bool hq) {
    if (it->full) { RenderFull(it, hq); return; }
    static const Pixels kEmpty;
    const bool vecLive = it->vec && it->preview.empty();
    const Pixels& src = (it->video || vecLive) ? kEmpty : (it->preview.empty() ? XF(it) : it->preview);
    const Pixels* disp = &src;
    bool direct = !it->video && !vecLive && !IsCropped(it) && it->w == src.w && it->h == src.h;
    if (it->video) {
        GrabVideoRegion(it, it->offX, it->offY, it->w, it->h, it->scaled);
        if (it->scaled.w != it->w || it->scaled.h != it->h) return;
        disp = &it->scaled;
    } else if (vecLive) {
        bool stale = it->scaled.w != it->w || it->scaled.h != it->h || it->scFW != it->zw || it->scFH != it->zh ||
                     it->scOX != it->offX || it->scOY != it->offY;
        if (stale || (hq && !it->scaledHQ)) {  // re-render the vector page at this exact size: always sharp
            GrabVideoRegion(it, it->offX, it->offY, it->w, it->h, it->scaled, !hq);
            it->scaledHQ = hq;
            it->scFW = it->zw; it->scFH = it->zh; it->scOX = it->offX; it->scOY = it->offY;
        }
        if (it->scaled.w != it->w || it->scaled.h != it->h) return;
        disp = &it->scaled;
    } else if (!direct) {
        bool stale = it->scaled.w != it->w || it->scaled.h != it->h || it->scFW != it->zw || it->scFH != it->zh ||
                     it->scOX != it->offX || it->scOY != it->offY;
        if (stale || (hq && !it->scaledHQ)) {
            int mode = 4;  // HQ cubic
            if (!hq) mode = ((size_t)src.w * src.h > 3000000 || IsCropped(it)) ? 0 : 3;
            if (it->scale >= 3.0) mode = 0;  // pixel-peeping: keep pixels crisp
            if (!ScaleRegion(src, it->zw, it->zh, it->offX, it->offY, it->w, it->h, it->scaled, mode)) return;
            it->scaledHQ = hq || (mode == 0 && it->scale >= 3.0);
            it->scFW = it->zw; it->scFH = it->zh; it->scOX = it->offX; it->scOY = it->offY;
        }
        disp = &it->scaled;
    }
    if (!EnsureDib(it)) return;
    GdiFlush();
    const size_t n = (size_t)it->w * it->h;
    uint32_t* d = it->bits;
    const uint32_t* s = disp->px.data();
    // alpha 0 pixels become alpha 1 so the whole image rectangle stays clickable
    for (size_t i = 0; i < n; ++i) {
        uint32_t p = s[i];
        d[i] = (p >> 24) ? p : 0x01000000u;
    }
    if (ShowOverlay(it) || !it->previewLabel.empty()) {
        const int W = it->w, H = it->h;
        bool full = ShowOverlay(it);
        float sc = DpiOf(it->hwnd) / 96.f;
        int bw = std::max(1, (int)std::lround(1.5f * sc));
        const uint32_t accent = 0x4F6BFF;
        // border
        if (full) {
        FillRoundRect(d, W, H, 0, 0, (float)W, (float)bw, 0, accent, 0.95f);
        FillRoundRect(d, W, H, 0, (float)(H - bw), (float)W, (float)H, 0, accent, 0.95f);
        FillRoundRect(d, W, H, 0, 0, (float)bw, (float)H, 0, accent, 0.95f);
        FillRoundRect(d, W, H, (float)(W - bw), 0, (float)W, (float)H, 0, accent, 0.95f);
        // close button
        float cx, cy, r;
        CloseButtonGeom(it, cx, cy, r);
        FillRoundRect(d, W, H, cx - r, cy - r, cx + r, cy + r, r, it->hoverClose ? 0xE5484D : 0x15151E,
                      it->hoverClose ? 0.95f : 0.62f);
        float k = r * 0.38f;
        DrawLine(d, W, H, cx - k, cy - k, cx + k, cy + k, 1.8f * sc, 0xFFFFFF, 1.f);
        DrawLine(d, W, H, cx - k, cy + k, cx + k, cy - k, 1.8f * sc, 0xFFFFFF, 1.f);
        }
        // info pill
        if (W >= (int)(150 * sc) && H >= (int)(70 * sc)) {
            int fontPx = (int)std::lround(12 * sc);
            wchar_t meta[128];
            std::wstring posTxt = PosText(it);
            swprintf(meta, 128, L"  ·  %d×%d  ·  %ls%ls%ls", TW(it), TH(it), PctText(it->scale).c_str(), posTxt.c_str(),
                     IsCropped(it) ? T(L"  ·  드래그로 이동") : L"");
            std::wstring name = FileNameOf(it->path);
            if (!it->previewLabel.empty()) { name = it->previewLabel; meta[0] = 0; }
            int maxW = W - (int)(24 * sc);
            Thumb3DUi u3 = GetThumb3DUi(it);
            if (u3.show) maxW -= (u3.bx1 - u3.bx0) + (int)(6 * sc);  // keep clear of the version badge
            TextMask tm = MakeText(name + meta, fontPx, false);
            while (tm.w > maxW && name.size() > 4) {
                name = name.substr(0, name.size() - 2);
                tm = MakeText(name + L"…" + meta, fontPx, false);
            }
            int padx = (int)(9 * sc), pady = (int)(4 * sc);
            BarGeom bg = GetBarGeom(it);
            int px0 = (int)(8 * sc), py1 = H - (bg.show ? bg.h : 0) - (int)(8 * sc);
            int py0 = py1 - tm.h - 2 * pady;
            FillRoundRect(d, W, H, (float)px0, (float)py0, (float)(px0 + tm.w + 2 * padx), (float)py1,
                          (py1 - py0) / 2.f, it->previewLabel.empty() ? 0x101018 : 0x2B3FC8, 0.78f);
            BlitText(d, W, H, tm, px0 + padx, py0 + pady, 0xFFFFFF);
        }
    }
    if (it->video) {
        BarGeom bg = GetBarGeom(it);
        DrawSubtitles(it, d, it->h, std::min(it->h, it->zh), bg);
        DrawVideoBar(it, d, bg);
    }
    DrawThumb3DUi(it, d);
    if (!it->hinted && it->vec && VecIsModel(it->vec)) {
        it->hinted = true;
        bool trunc = false;
        VecModelInfo(it->vec, &trunc);
        it->toast = trunc ? T(L"삼각형이 많아 300만 개까지만 표시합니다") : T(L"드래그: 회전  ·  휠 버튼 드래그: 이동");
        it->toastUntil = GetTickCount() + 2600;
        SetTimer(it->hwnd, TIMER_TOAST, 2650, nullptr);
    }
    DrawToast(it, d);
    Present(it);
}

static void ScheduleHQ(Item* it) { SetTimer(it->hwnd, TIMER_HQ, 140, nullptr); }

static double MinScale(Item* it) { return std::min(1.0, std::max(8.0 / TW(it), 8.0 / TH(it))); }
static const double kMaxScale = 32.0;
// Full screen "contain" fit: as large as possible while the whole picture stays visible.
static double FullFitScale(Item* it) {
    const RECT& m = it->fullRc;
    return std::min((double)(m.right - m.left) / TW(it), (double)(m.bottom - m.top) / TH(it));
}

// Place the whole zoomed image with its top-left at (ix, iy). When it is larger than the
// monitor work area the window is clamped to the work area and shows a pannable viewport.
static void SetGeometry(Item* it, int ix, int iy, double scale, bool hq) {
    const int tw = TW(it), th = TH(it);
    double maxS = it->full ? std::max(kMaxScale, FullFitScale(it)) : kMaxScale;
    scale = std::max(MinScale(it), std::min(maxS, scale));
    it->scale = scale;
    it->zw = std::max(1, (int)std::lround(tw * scale));
    it->zh = std::max(1, (int)std::lround(th * scale));
    if (it->full) {
        const RECT& m = it->fullRc;
        const int mw = m.right - m.left, mh = m.bottom - m.top;
        if (it->zw > mw) { ix = std::max((int)m.right - it->zw, std::min(ix, (int)m.left)); it->cropX = true; }
        else { ix = m.left + (mw - it->zw) / 2; it->cropX = false; }
        if (it->zh > mh) { iy = std::max((int)m.bottom - it->zh, std::min(iy, (int)m.top)); it->cropY = true; }
        else { iy = m.top + (mh - it->zh) / 2; it->cropY = false; }
        it->x = m.left; it->y = m.top; it->w = mw; it->h = mh;
        it->offX = m.left - ix; it->offY = m.top - iy;
        it->ix = ix; it->iy = iy;
        Render(it, hq);
        if (!hq) ScheduleHQ(it);
        return;
    }
    RECT wa;
    if (IsCropped(it)) wa = WorkAreaOf(it->hwnd);
    else {
        POINT c = {ix + std::min(it->zw, 4000) / 2, iy + std::min(it->zh, 4000) / 2};
        wa = WorkAreaAt(c);
    }
    const int waW = wa.right - wa.left, waH = wa.bottom - wa.top;
    if (it->zw > waW) {
        ix = std::max((int)wa.right - it->zw, std::min(ix, (int)wa.left));
        it->cropX = true; it->x = wa.left; it->w = waW; it->offX = wa.left - ix;
    } else {
        it->cropX = false; it->x = ix; it->w = it->zw; it->offX = 0;
    }
    if (it->zh > waH) {
        iy = std::max((int)wa.bottom - it->zh, std::min(iy, (int)wa.top));
        it->cropY = true; it->y = wa.top; it->h = waH; it->offY = wa.top - iy;
    } else {
        it->cropY = false; it->y = iy; it->h = it->zh; it->offY = 0;
    }
    it->ix = ix;
    it->iy = iy;
    Render(it, hq);
    if (!hq) ScheduleHQ(it);
}

// Zoom keeping the image point under `anchor` fixed (works inside a viewport too).
static void ZoomAt(Item* it, double newScale, POINT anchor, bool hq) {
    double maxS = it->full ? std::max(kMaxScale, FullFitScale(it)) : kMaxScale;
    newScale = std::max(MinScale(it), std::min(maxS, newScale));
    if (std::fabs(newScale - it->scale) < 1e-9) return;
    const int tw = TW(it), th = TH(it);
    int nw = std::max(1, (int)std::lround(tw * newScale)), nh = std::max(1, (int)std::lround(th * newScale));
    double fx = it->zw ? (double)(anchor.x - it->ix) / it->zw : 0.5;
    double fy = it->zh ? (double)(anchor.y - it->iy) / it->zh : 0.5;
    SetGeometry(it, anchor.x - (int)std::lround(fx * nw), anchor.y - (int)std::lround(fy * nh), newScale, hq);
}

// Move the image by (dx, dy): plain window move, or pan inside the viewport.
static void MoveBy(Item* it, int dx, int dy) {
    if (!dx && !dy) return;
    if (!IsCropped(it)) {
        SetWindowPos(it->hwnd, nullptr, it->x + dx, it->y + dy, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        SetGeometry(it, it->ix + dx, it->iy + dy, it->scale, false);
    }
}
static POINT CenterOf(Item* it) { return POINT{it->x + it->w / 2, it->y + it->h / 2}; }

static void FitToScreen(Item* it) {
    if (it->full) {
        SetGeometry(it, it->fullRc.left, it->fullRc.top, FullFitScale(it), true);
        return;
    }
    RECT wa = WorkAreaOf(it->hwnd);
    int W = wa.right - wa.left, H = wa.bottom - wa.top;
    double s = std::min(W * 0.92 / TW(it), H * 0.92 / TH(it));
    int nw = (int)std::lround(TW(it) * s), nh = (int)std::lround(TH(it) * s);
    SetGeometry(it, wa.left + (W - nw) / 2, wa.top + (H - nh) / 2, s, true);
}

static void ShowFullUi(Item* it) {
    it->uiUntil = GetTickCount() + 2200;
    SetTimer(it->hwnd, TIMER_UI, 2300, nullptr);
}

static void EnterFull(Item* it) {
    if (it->full) return;
    it->sIx = it->ix; it->sIy = it->iy; it->sScale = it->scale; it->sPath = it->path;
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromWindow(it->hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    it->fullRc = mi.rcMonitor;  // whole monitor, taskbar included
    it->full = true;
    it->hover = false; it->hoverClose = false;
    InvalidateScaled(it);
    const RECT& m = it->fullRc;
    double s = FullFitScale(it);  // fill the screen, keep the aspect ratio (small images are enlarged)
    SetWindowPos(it->hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    ShowFullUi(it);
    SetGeometry(it, m.left, m.top, s, true);
    SetForegroundWindow(it->hwnd);
    SetFocus(it->hwnd);
}

static void ExitFull(Item* it) {
    if (!it->full) return;
    it->full = false;
    it->cropX = it->cropY = false;
    KillTimer(it->hwnd, TIMER_UI);
    InvalidateScaled(it);
    if (!g_set.topmost) SetWindowPos(it->hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (_wcsicmp(it->sPath.c_str(), it->path.c_str()) == 0 && it->rot == 0 && !it->fh && !it->fv) {
        SetGeometry(it, it->sIx, it->sIy, it->sScale, true);
    } else {  // image changed while full screen: fit on the work area
        MONITORINFO mi = {sizeof(mi)};
        GetMonitorInfoW(MonitorFromRect(&it->fullRc, MONITOR_DEFAULTTONEAREST), &mi);
        RECT wa = mi.rcWork;
        int W = wa.right - wa.left, H = wa.bottom - wa.top;
        double s = std::min(1.0, std::min(W * 0.92 / TW(it), H * 0.92 / TH(it)));
        int nw = (int)std::lround(TW(it) * s), nh = (int)std::lround(TH(it) * s);
        SetGeometry(it, wa.left + (W - nw) / 2, wa.top + (H - nh) / 2, s, true);
    }
}

static void ToggleFull(Item* it) {
    if (it->full) ExitFull(it);
    else EnterFull(it);
}

// ---------------------------------------------------------------- video controls
static void ShowToast(Item* it, const std::wstring& text) {
    it->toast = text;
    it->toastUntil = GetTickCount() + 1100;
    SetTimer(it->hwnd, TIMER_TOAST, 1150, nullptr);
    Render(it, true);
}
static void ApplyAudio() {
    for (auto* o : g_items)
        if (o->video) VideoSetMuted(o->video, o->userMuted || o != g_audio);
}
static void SetAudioFocus(Item* it) {
    if (!it || !it->video || g_audio == it) return;
    g_audio = it;
    ApplyAudio();
}
static void AttachVideo(Item* it, Video* v) {
    it->video = v;
    if (++g_videoCount == 1) timeBeginPeriod(1);
    if (!g_audio) g_audio = it;
    ApplyAudio();
    SetTimer(it->hwnd, TIMER_VIDEO, 10, nullptr);
}
static void DetachVideo(Item* it) {
    if (!it->video) return;
    KillTimer(it->hwnd, TIMER_VIDEO);
    VideoClose(it->video);
    it->video = nullptr;
    it->scrubbing = false;
    if (--g_videoCount == 0) timeEndPeriod(1);
    if (g_audio == it) {
        g_audio = nullptr;
        for (auto* o : g_items) if (o != it && o->video) g_audio = o;
        ApplyAudio();
    }
}
// Finds subtitles next to the video (movie.smi, movie.srt, movie.ko.srt ...) and loads them.
static void AutoSubtitles(Item* it, const std::wstring& videoPath) {
    SubFree(it->subs);
    it->subs = nullptr;
    if (!it->video) return;
    std::wstring sp = SubFindFor(videoPath), err;
    if (sp.empty()) return;
    it->subs = SubLoad(sp, err);
    if (it->subs) {
        it->toast = std::wstring(T(L"자막: ")) + FileNameOf(sp);
        it->toastUntil = GetTickCount() + 2000;
        SetTimer(it->hwnd, TIMER_TOAST, 2050, nullptr);
    }
}
static void LoadSubtitles(Item* it, const std::wstring& path) {
    std::wstring err;
    SubTrack* t = SubLoad(path, err);
    if (!t) { MessageBoxW(it->hwnd, err.c_str(), APP_NAME, MB_ICONWARNING | MB_TOPMOST); return; }
    SubFree(it->subs);
    it->subs = t;
    it->subsOn = true;
    ShowToast(it, std::wstring(T(L"자막: ")) + FileNameOf(path));
}

static void TogglePlay(Item* it) {
    if (!it->video) return;
    if (VideoPaused(it->video)) { VideoPlay(it->video); ShowToast(it, T(L"▶  재생")); }
    else { VideoPause(it->video); ShowToast(it, T(L"❚❚  일시정지")); }
}
static void SeekBy(Item* it, double sec) {
    if (!it->video) return;
    VideoSeek(it->video, VideoTime(it->video) + sec);
    ShowToast(it, (sec < 0 ? L"◀◀  " : L"▶▶  ") + FmtTime(std::max(0.0, VideoTime(it->video) + sec)));
}
static void StepFrame(Item* it, int dir) {
    if (!it->video) return;
    if (!VideoPaused(it->video)) VideoPause(it->video);
    VideoSeek(it->video, VideoTime(it->video) + dir / 30.0);
}
static void ChangeVolume(Item* it, double delta) {
    if (!it->video) return;
    VideoSetVolume(it->video, VideoVolume(it->video) + delta);
    it->userMuted = false;
    SetAudioFocus(it);
    ApplyAudio();
    wchar_t b[48];
    swprintf(b, 48, T(L"볼륨 %d%%"), (int)std::lround(VideoVolume(it->video) * 100));
    ShowToast(it, b);
}
static void ToggleMute(Item* it) {
    if (!it->video) return;
    it->userMuted = !it->userMuted;
    if (!it->userMuted) SetAudioFocus(it);
    ApplyAudio();
    ShowToast(it, it->userMuted ? T(L"소리 끔") : T(L"소리 켬"));
}
static const double kRates[] = {0.25, 0.5, 0.75, 1.0, 1.25, 1.5, 2.0};
static void SetRate(Item* it, double r) {
    if (!it->video) return;
    VideoSetRate(it->video, r);
    wchar_t b[32];
    swprintf(b, 32, T(L"속도 %g×"), r);
    ShowToast(it, b);
}
static void StepRate(Item* it, int dir) {
    if (!it->video) return;
    double cur = VideoRate(it->video);
    int idx = 3;
    for (int i = 0; i < 7; ++i) if (std::fabs(kRates[i] - cur) < 0.01) idx = i;
    idx = std::max(0, std::min(6, idx + dir));
    SetRate(it, kRates[idx]);
}
static void SeekToBar(Item* it, int mx) {
    BarGeom g = GetBarGeom(it);
    double dur = VideoDuration(it->video);
    if (!g.show || dur <= 0 || g.trackX1 <= g.trackX0) return;
    double f = std::max(0.0, std::min(1.0, (mx - g.trackX0) / (double)(g.trackX1 - g.trackX0)));
    VideoSeek(it->video, f * dur);
    Render(it, true);
}

// Rotation keeps the visual center fixed. dRot quarter turns clockwise.
static void Rotate(Item* it, int dRot) {
    POINT c = CenterOf(it);
    bool wasFit = it->full && std::fabs(it->scale - FullFitScale(it)) < 0.004;
    dRot = ((dRot % 4) + 4) % 4;
    if (dRot & 1) std::swap(it->fh, it->fv);  // R∘H = V∘R
    it->rot = (it->rot + dRot) % 4;
    if (it->fh && it->fv) { it->fh = it->fv = false; it->rot = (it->rot + 2) % 4; }
    InvalidateXf(it);
    if (wasFit) { FitToScreen(it); return; }  // full screen stays filled after turning
    int nw = (int)std::lround(TW(it) * it->scale), nh = (int)std::lround(TH(it) * it->scale);
    SetGeometry(it, c.x - nw / 2, c.y - nh / 2, it->scale, true);
}
static void Flip(Item* it, bool horizontal) {
    if (horizontal) it->fh = !it->fh;
    else it->fv = !it->fv;
    if (it->fh && it->fv) { it->fh = it->fv = false; it->rot = (it->rot + 2) % 4; }
    InvalidateXf(it);
    Render(it, true);
}
static void ResetTransform(Item* it) {
    POINT c = CenterOf(it);
    bool wasFit = it->full && std::fabs(it->scale - FullFitScale(it)) < 0.004;
    it->rot = 0;
    it->fh = it->fv = false;
    InvalidateXf(it);
    if (wasFit) { FitToScreen(it); return; }  // full screen stays filled after turning
    int nw = (int)std::lround(TW(it) * it->scale), nh = (int)std::lround(TH(it) * it->scale);
    SetGeometry(it, c.x - nw / 2, c.y - nh / 2, it->scale, true);
}

static void ApplyTopmost() {
    for (auto* it : g_items)
        SetWindowPos(it->hwnd, g_set.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// ---------------------------------------------------------------- arrange (justified rows)
static void ArrangeItems(const std::vector<Item*>& items, POINT where) {
    if (items.empty()) return;
    RECT wa = WorkAreaAt(where);
    int dpi = MonitorDpi(where);
    const double margin = MulDiv(18, dpi, 96), gap = MulDiv(10, dpi, 96);
    const double W = (wa.right - wa.left) - 2 * margin, H = (wa.bottom - wa.top) - 2 * margin;
    const int n = (int)items.size();
    std::vector<double> asp(n), th(n), pre(n + 1, 0.0);
    for (int i = 0; i < n; ++i) {
        th[i] = TH(items[i]);
        asp[i] = (double)TW(items[i]) / th[i];
        pre[i + 1] = pre[i] + asp[i];
    }
    const double A = pre[n];
    // Row height that makes the row fill W, never upscaling an image beyond 100%.
    auto rowHeight = [&](int s, int e) {
        double maxTh = 0;
        for (int i = s; i < e; ++i) maxTh = std::max(maxTh, th[i]);
        double avail = W - gap * (e - s - 1);
        auto width = [&](double h) { double w = 0; for (int i = s; i < e; ++i) w += asp[i] * std::min(h, th[i]); return w; };
        if (width(maxTh) <= avail) return maxTh;
        double lo = 0, hi = maxTh;
        for (int k = 0; k < 40; ++k) { double mid = (lo + hi) / 2; if (width(mid) > avail) hi = mid; else lo = mid; }
        return lo;
    };
    struct Layout { std::vector<int> starts; std::vector<double> rowH; double f = 1, score = -1; };
    Layout best;
    const int maxR = std::min(n, 40);
    const double INF = 1e300;
    for (int r = 1; r <= maxR; ++r) {
        // optimal contiguous partition into r rows with balanced aspect sums
        double target = A / r;
        std::vector<std::vector<double>> dp(r + 1, std::vector<double>(n + 1, INF));
        std::vector<std::vector<int>> from(r + 1, std::vector<int>(n + 1, -1));
        dp[0][0] = 0;
        for (int k = 1; k <= r; ++k)
            for (int i = k; i <= n - (r - k); ++i)
                for (int j = k - 1; j < i; ++j) {
                    if (dp[k - 1][j] >= INF) continue;
                    double d = (pre[i] - pre[j]) - target;
                    double c = dp[k - 1][j] + d * d;
                    if (c < dp[k][i]) { dp[k][i] = c; from[k][i] = j; }
                }
        if (dp[r][n] >= INF) continue;
        Layout L;
        L.starts.assign(r + 1, n);
        for (int k = r, i = n; k > 0; --k) { int j = from[k][i]; L.starts[k - 1] = j; i = j; }
        double sumH = gap * (r - 1);
        for (int k = 0; k < r; ++k) { double h = rowHeight(L.starts[k], L.starts[k + 1]); L.rowH.push_back(h); sumH += h; }
        L.f = std::min(1.0, H / sumH);
        double score = 0;
        for (int k = 0; k < r; ++k)
            for (int i = L.starts[k]; i < L.starts[k + 1]; ++i) {
                double dh = std::min(L.rowH[k], th[i]) * L.f;
                score += dh * dh * asp[i];
            }
        L.score = score;
        if (score > best.score * 1.0001) best = std::move(L);
    }
    if (best.score < 0) return;
    const int R = (int)best.rowH.size();
    double totalH = gap * (R - 1);
    for (double h : best.rowH) totalH += h * best.f;
    double y = wa.top + margin + (H - totalH) / 2;
    for (int k = 0; k < R; ++k) {
        double hh = best.rowH[k] * best.f;
        int s = best.starts[k], e = best.starts[k + 1];
        double rowW = gap * (e - s - 1);
        for (int i = s; i < e; ++i) rowW += asp[i] * std::min(best.rowH[k], th[i]) * best.f;
        double x = wa.left + margin + (W - rowW) / 2;
        for (int i = s; i < e; ++i) {
            Item* it = items[i];
            double dh = std::min(best.rowH[k], th[i]) * best.f;
            double dw = asp[i] * dh;
            SetGeometry(it, (int)std::lround(x), (int)std::lround(y + (hh - dh) / 2), dh / th[i], true);
            x += dw + gap;
        }
        y += hh + gap;
    }
}

static POINT CursorPt() { POINT p; GetCursorPos(&p); return p; }

// ---------------------------------------------------------------- clipboard paste (Ctrl+V, anywhere: Ctrl+Shift+Alt+V)
static void OpenPaths(const std::vector<std::wstring>& paths, bool fromDrop, POINT where);
static std::wstring PastedDir() { return JoinPath(g_dataDir, L"Pasted"); }

// What a browser / Explorer / Photoshop put on the clipboard: files, a PNG (keeps transparency), a bitmap, or an <img> address.
static void ReadClipboard(Pixels& img, std::vector<std::wstring>& files, std::wstring& url) {
    bool open = false;
    for (int i = 0; i < 10 && !(open = OpenClipboard(g_host) != FALSE); ++i) Sleep(30);  // another app may hold it briefly
    if (!open) return;
    auto bytesOf = [](UINT cf, std::vector<BYTE>& out) {
        HANDLE h = GetClipboardData(cf);
        if (!h) return false;
        SIZE_T n = GlobalSize(h);
        const BYTE* p = (const BYTE*)GlobalLock(h);
        if (!p) return false;
        out.assign(p, p + n);
        GlobalUnlock(h);
        return !out.empty();
    };
    if (IsClipboardFormatAvailable(CF_HDROP)) {
        if (HDROP hd = (HDROP)GetClipboardData(CF_HDROP)) {
            UINT n = DragQueryFileW(hd, 0xFFFFFFFF, nullptr, 0);
            for (UINT i = 0; i < n; ++i) {
                wchar_t buf[MAX_PATH * 4];
                if (DragQueryFileW(hd, i, buf, MAX_PATH * 4)) files.push_back(buf);
            }
        }
    }
    std::vector<BYTE> b;
    UINT cfPng = RegisterClipboardFormatW(L"PNG");
    if (files.empty() && cfPng && IsClipboardFormatAvailable(cfPng) && bytesOf(cfPng, b)) DecodeBytes(b, img);
    if (files.empty() && img.empty() && IsClipboardFormatAvailable(CF_DIBV5) && bytesOf(CF_DIBV5, b)) t3d::DibToPixels(b.data(), b.size(), img);
    if (files.empty() && img.empty() && IsClipboardFormatAvailable(CF_DIB) && bytesOf(CF_DIB, b)) t3d::DibToPixels(b.data(), b.size(), img);
    UINT cfHtml = RegisterClipboardFormatW(L"HTML Format");
    if (files.empty() && img.empty() && cfHtml && IsClipboardFormatAvailable(cfHtml) && bytesOf(cfHtml, b)) {
        std::string h(b.begin(), b.end());
        size_t p = h.find("<img");
        if (p == std::string::npos) p = h.find("<IMG");
        size_t s = p == std::string::npos ? p : h.find("src=", p);
        if (s != std::string::npos) {
            s += 4;
            char q = h[s];
            size_t e = (q == '"' || q == '\'') ? h.find(q, ++s) : h.find_first_of(" >", s);
            if (e != std::string::npos) {
                std::string u = h.substr(s, e - s);
                size_t amp;
                while ((amp = u.find("&amp;")) != std::string::npos) u.replace(amp, 5, "&");
                if (u.compare(0, 7, "http://") == 0 || u.compare(0, 8, "https://") == 0) {
                    int n = MultiByteToWideChar(CP_UTF8, 0, u.c_str(), (int)u.size(), nullptr, 0);
                    url.assign(n, L'\0');
                    MultiByteToWideChar(CP_UTF8, 0, u.c_str(), (int)u.size(), &url[0], n);
                }
            }
        }
    }
    CloseClipboard();
}

static std::wstring NewPastePath(const wchar_t* ext) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t name[64];
    swprintf(name, 64, L"paste_%04d%02d%02d_%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::wstring base = JoinPath(PastedDir(), name), path = base + ext;
    for (int i = 2; FileExists(path); ++i) path = base + L"_" + std::to_wstring(i) + ext;
    return path;
}

// Puts the clipboard image on the board as a new window (saved under %APPDATA%\SmartViewer\Pasted, so
// sessions, rename and "save as" work like for any file). Returns false when there was nothing to paste.
static bool PasteClipboard(POINT where) {
    Pixels img;
    std::vector<std::wstring> files;
    std::wstring url, err;
    ReadClipboard(img, files, url);
    if (!files.empty()) { OpenPaths(files, true, where); return true; }
    CreateDirectoryW(PastedDir().c_str(), nullptr);
    std::wstring path;
    if (!img.empty()) {
        path = NewPastePath(L".png");
        if (!SaveImage(img, path, Fmt::PNG, 95, err)) {
            MessageBoxW(nullptr, err.c_str(), APP_NAME, MB_ICONERROR | MB_TOPMOST);
            return false;
        }
    } else if (!url.empty()) {  // only an address was copied: fetch the picture
        std::wstring tmp = NewPastePath(L".download");
        HCURSOR oc = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        bool ok = SUCCEEDED(URLDownloadToFileW(nullptr, url.c_str(), tmp.c_str(), 0, nullptr));
        SetCursor(oc);
        Pixels p;
        std::wstring fmt;
        if (ok && LoadImageFile(tmp, p, fmt, err)) {
            path = NewPastePath(L".png");
            ok = SaveImage(p, path, Fmt::PNG, 95, err);
        } else ok = false;
        DeleteFileW(tmp.c_str());
        if (!ok) path.clear();
    }
    if (path.empty()) {
        if (g_items.empty())
            MessageBoxW(nullptr, T(L"클립보드에 이미지가 없습니다.\n웹 페이지의 이미지를 오른쪽 클릭 → '이미지 복사' 후 다시 해 보세요."), APP_NAME,
                        MB_ICONINFORMATION | MB_TOPMOST);
        else
            Notify(APP_NAME, T(L"클립보드에 이미지가 없습니다."));
        return false;
    }
    OpenPaths({path}, true, where);
    return true;
}

static void ArrangeAll(POINT where) {
    for (auto* it : g_items) if (it->full) ExitFull(it);
    ArrangeItems(g_items, where);
}

// ---------------------------------------------------------------- sessions
static std::wstring SessionJson(const std::vector<Item*>& items) {
    std::wstring s = L"{\n  \"app\": \"SmartViewer\",\n  \"version\": 1,\n";
    s += std::wstring(L"  \"topmost\": ") + (g_set.topmost ? L"true" : L"false") + L",\n  \"items\": [\n";
    for (size_t i = 0; i < items.size(); ++i) {
        Item* it = items[i];
        wchar_t b[512];
        swprintf(b, 512, L"\", \"x\": %d, \"y\": %d, \"scale\": %.6f, \"rot\": %d, \"flipH\": %ls, \"flipV\": %ls, \"opacity\": %d, \"t\": %.3f, \"page\": %d, \"bg\": %ls}",
                 it->full ? it->sIx : it->ix, it->full ? it->sIy : it->iy, it->full ? it->sScale : it->scale, it->rot, it->fh ? L"true" : L"false", it->fv ? L"true" : L"false", (int)it->opacity, it->video ? VideoTime(it->video) : 0.0,
                 it->vec ? VecPage(it->vec) : 0, (it->vec && !it->vecTransparent) ? L"false" : L"true");
        s += L"    {\"path\": \"" + JEsc(it->path) + b;
        s += (i + 1 < items.size()) ? L",\n" : L"\n";
    }
    s += L"  ]\n}\n";
    return s;
}
static bool SaveSessionTo(const std::wstring& path) {
    if (g_items.empty()) return false;
    return WriteTextFileUtf8(path, SessionJson(g_items));
}
static void SaveLastSession() {
    if (!g_items.empty()) SaveSessionTo(LastSessionPath());
}

static Item* CreateItem(const std::wstring& path, std::wstring& err);
static ULONGLONG FileStamp(const std::wstring& path, ULONGLONG* size);
static void ShowItem(Item* it, bool activate);
static void CloseAllNoSave();

static std::wstring DefaultSessionName() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t b[64];
    swprintf(b, 64, T(L"세션_%04d%02d%02d_%02d%02d.svs"), t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    return b;
}

// Server a path would contact: L"\\\\host\\share" and L"\\\\?\\UNC\\host" -> host, device paths -> L".", local paths -> L"".
static std::wstring RemoteHostOf(const std::wstring& p) {
    auto sl = [](wchar_t c) { return c == L'\\' || c == L'/'; };
    if (p.size() >= 4 && sl(p[0]) && p[1] == L'?' && p[2] == L'?' && sl(p[3])) return L".";  // NT prefix "\\??\\": never legitimate here
    if (p.size() < 3 || !sl(p[0]) || !sl(p[1])) return L"";
    size_t i = 2;
    if ((p[2] == L'?' || p[2] == L'.') && p.size() > 3 && sl(p[3])) {
        if (p.find(L"..") != std::wstring::npos) return L".";  // Windows re-parses these and ".." can move to another server
        if (p.size() > 8 && _wcsnicmp(p.c_str() + 4, L"UNC", 3) == 0 && sl(p[7])) i = 8;
        else {
            // local only if it is a literal L"\\\\?\\X:\\..." path: with '/' or ".." Windows re-parses it and can land on a server
            bool lit = p.compare(0, 4, L"\\\\?\\") == 0 && p.size() > 6 && iswalpha(p[4]) && p[5] == L':' && p[6] == L'\\' &&
                       p.find(L'/') == std::wstring::npos && p.find(L"..") == std::wstring::npos;
            return lit ? L"" : L".";
        }
    }
    size_t e = i;
    while (e < p.size() && !sl(p[e])) ++e;
    if (e == i) return L".";  // two separators but no host name: not a local path either
    std::wstring h = p.substr(i, e - i);
    for (auto& c : h) c = (wchar_t)towlower(c);
    return h;
}

static bool LoadSession(const std::wstring& path) {
    std::wstring text;
    JVal root;
    if (!ReadTextFileUtf8(path, text) || !JParse(text, root) || root.t != JVal::Obj) {
        Notify(APP_NAME, T(L"세션 파일을 읽을 수 없습니다: ") + FileNameOf(path), NIIF_WARNING);
        return false;
    }
    const JVal* items = root.get(L"items");
    if (!items || items->t != JVal::Arr || items->a.empty()) {
        Notify(APP_NAME, T(L"세션에 이미지가 없습니다."), NIIF_WARNING);
        return false;
    }
    // A session from outside our own data folder must not make us contact other servers silently:
    // opening \\\\host\\... sends the Windows login to that host.
    std::wstring full = FullPath(path), dataDir = FullPath(g_dataDir) + L"\\";
    if (_wcsnicmp(full.c_str(), dataDir.c_str(), dataDir.size()) != 0) {
        std::wstring own = RemoteHostOf(full), hosts;
        for (auto& v : items->a) {
            if (v.t != JVal::Obj) continue;
            // both as written and as CreateItem will open it (FullPath)
            std::wstring raw = v.str(L"path"), h = RemoteHostOf(raw);
            if (h.empty() || (h != L"." && h == own)) h = RemoteHostOf(FullPath(raw));
            if (h.empty() || (h != L"." && h == own)) continue;
            std::wstring line = L"\n\\\\" + h;
            if (hosts.find(line + L"\n") == std::wstring::npos) hosts += line + L"\n";
        }
        if (!hosts.empty() &&
            MessageBoxW(nullptr, (std::wstring(T(L"이 세션은 다음 네트워크 위치의 파일을 엽니다. 믿을 수 있는 세션일 때만 계속하세요.\n")) + hosts).c_str(),
                        APP_NAME, MB_ICONWARNING | MB_OKCANCEL | MB_DEFBUTTON2 | MB_TOPMOST) != IDOK)
            return false;
    }
    HCURSOR oc = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    if (!g_items.empty()) { SaveLastSession(); CloseAllNoSave(); }
    g_set.topmost = root.boolean(L"topmost", g_set.topmost);
    int missing = 0;
    std::vector<Item*> created;
    for (auto& v : items->a) {
        if (v.t != JVal::Obj) continue;
        std::wstring p = v.str(L"path");
        std::wstring err;
        Item* it = p.empty() ? nullptr : CreateItem(p, err);
        if (!it) { ++missing; continue; }
        int rot = ((int)v.num(L"rot", 0) % 4 + 4) % 4;
        it->rot = rot;
        it->fh = v.boolean(L"flipH", false);
        if (it->vec) {
            int pg = (int)v.num(L"page", 0);
            if (pg > 0) VecSetPage(it->vec, pg);
            it->vecTransparent = v.boolean(L"bg", it->vecTransparent);
        }
        it->fv = v.boolean(L"flipV", false);
        it->opacity = (BYTE)std::max(20, std::min(255, (int)v.num(L"opacity", 255)));
        if (it->video && v.num(L"t", 0) > 0) VideoSeek(it->video, v.num(L"t", 0));
        InvalidateXf(it);
        SetGeometry(it, (int)v.num(L"x", 100), (int)v.num(L"y", 100), v.num(L"scale", 1.0), true);
        // keep reachable when monitors changed
        RECT r = {it->x, it->y, it->x + it->w, it->y + it->h};
        if (!MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) {
            RECT wa = WorkAreaAt(CursorPt());
            SetGeometry(it, wa.left + 40 + (int)created.size() * 30, wa.top + 40 + (int)created.size() * 30, it->scale, true);
        }
        created.push_back(it);
    }
    for (size_t i = 0; i < created.size(); ++i) ShowItem(created[i], i + 1 == created.size());
    ApplyTopmost();
    SetCursor(oc);
    UpdateTrayTip();
    if (created.empty()) {
        Notify(APP_NAME, T(L"세션의 이미지 파일을 찾을 수 없습니다."), NIIF_WARNING);
        PostMessageW(g_host, WM_APP_CHECKEXIT, 0, 0);
        return false;
    }
    if (missing) {
        wchar_t b[128];
        swprintf(b, 128, T(L"이미지 %d개를 찾을 수 없어 건너뛰었습니다."), missing);
        Notify(T(L"세션 불러오기"), b, NIIF_WARNING);
    }
    AddRecent(path);
    return true;
}

// ---------------------------------------------------------------- file dialogs
static std::wstring MakeFilter(std::initializer_list<std::pair<const wchar_t*, const wchar_t*>> list) {
    std::wstring f;
    for (auto& p : list) { f += p.first; f += L'\0'; f += p.second; f += L'\0'; }
    f += L'\0';
    return f;
}

static std::vector<std::wstring> AskOpenFiles(HWND owner) {
    std::vector<wchar_t> buf(65536, 0);
    std::wstring filter = MakeFilter({
        {T(L"이미지 · 동영상 · 세션"), L"*.jpg;*.jpeg;*.jpe;*.jfif;*.png;*.bmp;*.dib;*.gif;*.tif;*.tiff;*.ico;*.webp;*.heic;*.heif;*.avif;*.jxr;*.wdp;*.dds;*.jxl;*.mp4;*.m4v;*.mov;*.wmv;*.avi;*.ai;*.pdf;*.max;*.blend;*.skp;*.svs"},
        {T(L"동영상 (*.mp4, *.mov, *.wmv, *.avi)"), L"*.mp4;*.m4v;*.mov;*.wmv;*.avi"},
        {L"AI / PDF (*.ai, *.pdf)", L"*.ai;*.pdf"},
        {T(L"3D 파일 미리보기 (*.max, *.blend, *.skp)"), L"*.max;*.blend;*.skp"},
        {T(L"Smart Viewer 세션 (*.svs)"), L"*.svs"},
        {T(L"모든 파일"), L"*.*"}});
    OPENFILENAMEW ofn = {sizeof(ofn)};
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = (DWORD)buf.size();
    ofn.lpstrTitle = T(L"Smart Viewer — 이미지 열기 (여러 개 선택 가능)");
    ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    std::vector<std::wstring> out;
    g_modal++;
    BOOL ok = GetOpenFileNameW(&ofn);
    g_modal--;
    if (!ok) return out;
    const wchar_t* p = buf.data();
    std::wstring first = p;
    p += first.size() + 1;
    if (!*p) { out.push_back(first); return out; }
    while (*p) {
        std::wstring name = p;
        out.push_back(JoinPath(first, name));
        p += name.size() + 1;
    }
    return out;
}

static bool AskSavePath(HWND owner, const std::wstring& title, const std::wstring& filter, const wchar_t* defExt,
                        const std::wstring& initialDir, const std::wstring& defaultName, std::wstring& out) {
    std::vector<wchar_t> buf(4096, 0);
    wcsncpy(buf.data(), defaultName.c_str(), buf.size() - 1);
    OPENFILENAMEW ofn = {sizeof(ofn)};
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = (DWORD)buf.size();
    ofn.lpstrInitialDir = initialDir.empty() ? nullptr : initialDir.c_str();
    ofn.lpstrTitle = title.c_str();
    ofn.lpstrDefExt = defExt;
    ofn.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOREADONLYRETURN;
    g_modal++;
    BOOL ok = GetSaveFileNameW(&ofn);
    g_modal--;
    if (!ok) return false;
    out = buf.data();
    return true;
}

// ---------------------------------------------------------------- items lifecycle
static LRESULT CALLBACK ItemProc(HWND, UINT, WPARAM, LPARAM);

static Item* CreateItem(const std::wstring& path, std::wstring& err) {
    auto* it = new Item();
    it->path = FullPath(path);
    if (IsVectorExt(it->path)) {
        VecDoc* d = VecOpen(it->path, err);
        if (!d) { delete it; return nullptr; }
        it->vec = d;
        it->vecTransparent = HasExt(it->path, L".ai");
        it->fmt = VecFormatName(d, it->path);
        FileStamp(it->path, &it->fileSize);
        DWORD exd = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_ACCEPTFILES | (g_set.topmost ? WS_EX_TOPMOST : 0);
        it->hwnd = CreateWindowExW(exd, kItemClass, FileNameOf(it->path).c_str(), WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, g_inst, it);
        if (!it->hwnd) { VecClose(d); err = T(L"창을 만들 수 없습니다."); delete it; return nullptr; }
        g_items.push_back(it);
        return it;
    }
    if (IsVideoExt(it->path)) {
        DWORD exv = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_ACCEPTFILES | (g_set.topmost ? WS_EX_TOPMOST : 0);
        it->hwnd = CreateWindowExW(exv, kItemClass, FileNameOf(it->path).c_str(), WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, g_inst, it);
        if (!it->hwnd) { err = T(L"창을 만들 수 없습니다."); delete it; return nullptr; }
        Video* v = VideoOpen(it->path, it->hwnd, WM_APP_VIDEOEVT, g_audio != nullptr, err);
        if (!v) { DestroyWindow(it->hwnd); return nullptr; }  // WM_DESTROY frees the item
        const wchar_t* e = PathFindExtensionW(it->path.c_str());
        it->fmt = (e && *e) ? std::wstring(e + 1) : L"VIDEO";
        for (auto& c : it->fmt) c = (wchar_t)towupper(c);
        FileStamp(it->path, &it->fileSize);
        g_items.push_back(it);
        AttachVideo(it, v);
        AutoSubtitles(it, it->path);
        return it;
    }
    if (!LoadImageFile(it->path, it->base, it->fmt, err)) { delete it; return nullptr; }
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(it->path.c_str(), GetFileExInfoStandard, &fa))
        it->fileSize = ((ULONGLONG)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_ACCEPTFILES | (g_set.topmost ? WS_EX_TOPMOST : 0);
    it->hwnd = CreateWindowExW(ex, kItemClass, FileNameOf(it->path).c_str(), WS_POPUP, 0, 0, 1, 1, nullptr, nullptr,
                               g_inst, it);
    if (!it->hwnd) { err = T(L"창을 만들 수 없습니다."); delete it; return nullptr; }
    g_items.push_back(it);
    return it;
}

static void ShowItem(Item* it, bool activate) {
    ShowWindow(it->hwnd, activate ? SW_SHOW : SW_SHOWNA);
    if (activate) SetForegroundWindow(it->hwnd);
}

static void CloseItem(Item* it) {
    if (g_items.size() == 1) SaveLastSession();
    DestroyWindow(it->hwnd);
}
static void CloseAllNoSave() {
    std::vector<Item*> copy = g_items;
    for (auto* it : copy) DestroyWindow(it->hwnd);
}
static void CloseAll() {
    SaveLastSession();
    CloseAllNoSave();
}

static void ExpandPaths(const std::vector<std::wstring>& in, std::vector<std::wstring>& images, std::vector<std::wstring>& sessions) {
    for (auto& raw : in) {
        if (raw.empty()) continue;
        std::wstring p = FullPath(raw);
        if (IsDir(p)) {
            std::vector<std::wstring> found;
            WIN32_FIND_DATAW fd;
            HANDLE h = FindFirstFileW(JoinPath(p, L"*").c_str(), &fd);
            if (h != INVALID_HANDLE_VALUE) {
                do {
                    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                    std::wstring f = JoinPath(p, fd.cFileName);
                    if (IsImageExt(f) || IsVideoExt(f) || IsVectorExt(f)) found.push_back(f);
                } while (FindNextFileW(h, &fd));
                FindClose(h);
            }
            std::sort(found.begin(), found.end(), [](const std::wstring& a, const std::wstring& b) {
                return StrCmpLogicalW(a.c_str(), b.c_str()) < 0;
            });
            images.insert(images.end(), found.begin(), found.end());
        } else if (HasExt(p, L".svs")) {
            sessions.push_back(p);
        } else {
            images.push_back(p);
        }
    }
}


// ---------------------------------------------------------------- folder navigation (← / →)
static void ListFolderImages(const std::wstring& dir, std::vector<std::wstring>& out) {
    out.clear();
    if (dir.empty()) return;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(JoinPath(dir, L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN)) continue;
        std::wstring f = JoinPath(dir, fd.cFileName);
        if (IsImageExt(f) || IsVideoExt(f) || IsVectorExt(f)) out.push_back(f);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    // same order as Explorer's name sort (file2 < file10)
    std::sort(out.begin(), out.end(), [](const std::wstring& a, const std::wstring& b) {
        return StrCmpLogicalW(FileNameOf(a).c_str(), FileNameOf(b).c_str()) < 0;
    });
}

static int IndexInList(const std::vector<std::wstring>& files, const std::wstring& path) {
    for (size_t i = 0; i < files.size(); ++i)
        if (_wcsicmp(files[i].c_str(), path.c_str()) == 0) return (int)i;
    return -1;
}

static void UpdateFolderPos(Item* it) {
    std::vector<std::wstring> files;
    ListFolderImages(DirOf(it->path), files);
    it->folderCount = (int)files.size();
    it->folderIdx = IndexInList(files, it->path);
}

// Background prefetch of the next image so arrow-key browsing feels instant.
struct Prefetched {
    std::wstring path, fmt;
    ULONGLONG stamp = 0;
    bool ok = false;
    Pixels px;
};
static std::vector<std::unique_ptr<Prefetched>> g_prefetch;  // newest last, max 2
static std::vector<std::wstring> g_inflight;

static ULONGLONG FileStamp(const std::wstring& path, ULONGLONG* size) {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) return 0;
    if (size) *size = ((ULONGLONG)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    return (((ULONGLONG)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime) ^
           (((ULONGLONG)fa.nFileSizeHigh << 32) | fa.nFileSizeLow);
}

static void StartPrefetch(const std::wstring& path) {
    if (IsVideoExt(path) || IsVectorExt(path)) return;
    for (auto& p : g_prefetch) if (_wcsicmp(p->path.c_str(), path.c_str()) == 0) return;
    for (auto& p : g_inflight) if (_wcsicmp(p.c_str(), path.c_str()) == 0) return;
    if (g_inflight.size() >= 2) return;
    ULONGLONG size = 0;
    ULONGLONG stamp = FileStamp(path, &size);
    if (!stamp || size > 80ULL * 1024 * 1024) return;
    g_inflight.push_back(path);
    HWND host = g_host;
    std::thread([path, stamp, host]() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        auto* r = new Prefetched();
        r->path = path;
        r->stamp = stamp;
        if (WicInit()) {
            std::wstring err;
            r->ok = LoadImageFile(path, r->px, r->fmt, err);
        }
        WicShutdown();
        CoUninitialize();
        if (!PostMessageW(host, WM_APP_PREFETCHED, 0, (LPARAM)r)) delete r;
    }).detach();
}

static void OnPrefetched(Prefetched* r) {
    std::unique_ptr<Prefetched> up(r);
    g_inflight.erase(std::remove_if(g_inflight.begin(), g_inflight.end(),
                                    [&](const std::wstring& s) { return _wcsicmp(s.c_str(), r->path.c_str()) == 0; }),
                     g_inflight.end());
    if (!r->ok) return;
    g_prefetch.push_back(std::move(up));
    while (g_prefetch.size() > 2) g_prefetch.erase(g_prefetch.begin());
}

static bool TakePrefetched(const std::wstring& path, Pixels& px, std::wstring& fmt) {
    for (size_t i = 0; i < g_prefetch.size(); ++i) {
        auto& p = g_prefetch[i];
        if (_wcsicmp(p->path.c_str(), path.c_str()) != 0) continue;
        bool fresh = p->stamp == FileStamp(path, nullptr);
        if (fresh) { px = std::move(p->px); fmt = p->fmt; }
        g_prefetch.erase(g_prefetch.begin() + i);
        return fresh;
    }
    return false;
}

// Swap the image shown in this window, keeping its place on screen.
static void ReplaceImage(Item* it, const std::wstring& path, Pixels&& px, const std::wstring& fmt, Video* nv = nullptr,
                         VecDoc* nd = nullptr) {
    POINT c = CenterOf(it);
    int boxW = it->w, boxH = it->h;
    bool single = g_items.size() == 1;
    bool hadAudio = g_audio == it;
    DetachVideo(it);
    if (it->vec) { VecClose(it->vec); it->vec = nullptr; }
    if (nd) { it->vec = nd; it->vecTransparent = HasExt(path, L".ai"); }
    if (nv) {
        AttachVideo(it, nv);
        if (hadAudio) SetAudioFocus(it);
    }
    AutoSubtitles(it, path);  // the next video's own subtitles (or none for an image)
    if (it->full) {
        it->path = path; it->fmt = fmt; it->base = std::move(px);
        it->rot = 0; it->fh = it->fv = false;
        it->preview = Pixels(); it->previewLabel.clear();
        InvalidateXf(it);
        FileStamp(path, &it->fileSize);
        SetWindowTextW(it->hwnd, FileNameOf(path).c_str());
        const RECT& m = it->fullRc;
        double s = FullFitScale(it);  // fill the screen, keep the aspect ratio (small images are enlarged)
        ShowFullUi(it);
        SetGeometry(it, m.left, m.top, s, true);
        return;
    }
    it->path = path;
    it->fmt = fmt;
    it->base = std::move(px);
    it->rot = 0;
    it->fh = it->fv = false;
    it->preview = Pixels();
    it->previewLabel.clear();
    InvalidateXf(it);
    FileStamp(path, &it->fileSize);
    SetWindowTextW(it->hwnd, FileNameOf(path).c_str());
    RECT wa = WorkAreaAt(c);
    int waW = wa.right - wa.left, waH = wa.bottom - wa.top;
    double s;
    if (single) s = std::min(1.0, std::min(waW * 0.92 / TW(it), waH * 0.92 / TH(it)));   // fit screen, never upscale
    else s = std::min(1.0, std::min((double)boxW / TW(it), (double)boxH / TH(it)));      // keep the board layout
    int nw = std::max(1, (int)std::lround(TW(it) * s)), nh = std::max(1, (int)std::lround(TH(it) * s));
    int x = c.x - nw / 2, y = c.y - nh / 2;
    if (single) {
        x = std::max((int)wa.left, std::min(x, (int)wa.right - nw));
        y = std::max((int)wa.top, std::min(y, (int)wa.bottom - nh));
    }
    it->cropX = it->cropY = false;
    SetGeometry(it, x, y, s, true);
}

// Show another page / artboard of an AI or PDF in the same window.
static void GoToPage(Item* it, int page) {
    if (!it->vec || page < 0 || page >= VecPageCount(it->vec) || page == VecPage(it->vec)) return;
    // Keep the zoom the user chose; only the page changes (like turning pages in a PDF reader).
    const double s = it->scale;
    const bool fullFit = it->full && std::fabs(s - FullFitScale(it)) < 0.004;
    const POINT c = CenterOf(it);
    const int oldIx = it->ix;
    const bool wasCropX = it->cropX, wasCropY = it->cropY;
    if (!VecSetPage(it->vec, page)) return;
    InvalidateXf(it);
    wchar_t b[48];
    swprintf(b, 48, T(L"페이지 %d / %d"), page + 1, VecPageCount(it->vec));
    if (it->full) {
        ShowFullUi(it);
        if (fullFit) FitToScreen(it);                                 // was fitted: fit the new page too
        else SetGeometry(it, oldIx, it->fullRc.top, s, true);         // same zoom, top of the new page
    } else {
        RECT wa = WorkAreaAt(c);
        const int nw = std::max(1, (int)std::lround(TW(it) * s)), nh = std::max(1, (int)std::lround(TH(it) * s));
        // zoomed in past the screen: keep the horizontal position and start at the top of the page
        int x = wasCropX && nw > wa.right - wa.left ? oldIx : c.x - nw / 2;
        int y = (wasCropY || nh > wa.bottom - wa.top) ? (int)wa.top : c.y - nh / 2;
        SetGeometry(it, x, y, s, true);
    }
    ShowToast(it, b);
}

// step: +1 next, -1 previous; to: 0 = relative, 1 = first, 2 = last
static void NavigateFolder(Item* it, int step, int to = 0) {
    if (it->vec && to == 0) {  // multi-page AI / PDF: pages first, then the next file
        int np = VecPage(it->vec) + step;
        if (np >= 0 && np < VecPageCount(it->vec)) { GoToPage(it, np); return; }
    }
    std::vector<std::wstring> files;
    ListFolderImages(DirOf(it->path), files);
    const int n = (int)files.size();
    int cur = IndexInList(files, it->path);
    if (n == 0 || (n == 1 && cur == 0)) {
        Notify(APP_NAME, T(L"이 폴더에는 다른 이미지가 없습니다."));
        return;
    }
    if (cur < 0) {  // current file was renamed/deleted: continue from where it would sort
        int pos = 0;
        std::wstring me = FileNameOf(it->path);
        while (pos < n && StrCmpLogicalW(FileNameOf(files[pos]).c_str(), me.c_str()) < 0) ++pos;
        cur = step > 0 ? pos - 1 : pos;
    }
    int idx;
    if (to == 1) { idx = 0; step = 1; }
    else if (to == 2) { idx = n - 1; step = -1; }
    else idx = ((cur + step) % n + n) % n;
    HCURSOR oc = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    for (int tries = 0; tries < n; ++tries, idx = ((idx + step) % n + n) % n) {
        if (idx == cur && to == 0) break;
        Pixels px;
        std::wstring fmt, err;
        Video* nv = nullptr;
        VecDoc* nd = nullptr;
        bool ok;
        if (IsVectorExt(files[idx])) {
            nd = VecOpen(files[idx], err);
            ok = nd != nullptr;
            fmt = VecFormatName(nd, files[idx]);
            if (nd && step < 0 && to == 0 && VecPageCount(nd) > 1) VecSetPage(nd, VecPageCount(nd) - 1);  // coming back: last page
        } else if (IsVideoExt(files[idx])) {
            nv = VideoOpen(files[idx], it->hwnd, WM_APP_VIDEOEVT, g_audio && g_audio != it, err);
            ok = nv != nullptr;
            const wchar_t* e = PathFindExtensionW(files[idx].c_str());
            fmt = (e && *e) ? std::wstring(e + 1) : L"VIDEO";
            for (auto& ch : fmt) ch = (wchar_t)towupper(ch);
        } else {
            ok = TakePrefetched(files[idx], px, fmt) || LoadImageFile(files[idx], px, fmt, err);
        }
        if (!ok) continue;  // unreadable file: skip it
        ReplaceImage(it, files[idx], std::move(px), fmt, nv, nd);
        it->folderIdx = idx;
        it->folderCount = n;
        SetCursor(oc);
        Render(it, true);
        int dir = step >= 0 ? 1 : -1;
        StartPrefetch(files[((idx + dir) % n + n) % n]);
        return;
    }
    SetCursor(oc);
    Notify(APP_NAME, T(L"열 수 있는 다른 이미지·동영상이 없습니다."), NIIF_WARNING);
}

// fromDrop: drag & drop adds to the board; otherwise "open" semantics (may replace)
static void OpenPaths(const std::vector<std::wstring>& paths, bool fromDrop, POINT where) {
    std::vector<std::wstring> images, sessions;
    ExpandPaths(paths, images, sessions);
    if (!sessions.empty() && images.empty()) {
        if (!LoadSession(sessions.front())) PostMessageW(g_host, WM_APP_CHECKEXIT, 0, 0);  // nothing opened: do not linger
        return;
    }
    if (images.empty()) { PostMessageW(g_host, WM_APP_CHECKEXIT, 0, 0); return; }
    if (images.size() > 200) images.resize(200);

    HCURSOR oc = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    if (!fromDrop && g_set.replaceOnOpen && !g_items.empty()) CloseAll();

    // skip files already on the board
    std::vector<Item*> created;
    std::vector<std::wstring> failed;
    for (auto& p : images) {
        bool dup = false;
        for (auto* it : g_items) if (_wcsicmp(it->path.c_str(), p.c_str()) == 0) { dup = true; break; }
        if (dup) continue;
        std::wstring err;
        Item* it = CreateItem(p, err);
        if (it) created.push_back(it);
        else failed.push_back(FileNameOf(p));
    }
    if (!created.empty()) {
        if (g_set.autoArrange || g_items.size() == created.size()) {
            ArrangeAll(where);
        } else {
            // place new images cascading from the drop / cursor point
            RECT wa = WorkAreaAt(where);
            int step = MulDiv(28, MonitorDpi(where), 96);
            for (size_t i = 0; i < created.size(); ++i) {
                Item* it = created[i];
                double s = std::min(1.0, std::min((wa.right - wa.left) * 0.6 / TW(it), (wa.bottom - wa.top) * 0.6 / TH(it)));
                int w = (int)(TW(it) * s), h = (int)(TH(it) * s);
                int x = std::max((int)wa.left, std::min((int)where.x - w / 2 + (int)i * step, (int)(wa.right - w)));
                int y = std::max((int)wa.top, std::min((int)where.y - h / 2 + (int)i * step, (int)(wa.bottom - h)));
                SetGeometry(it, x, y, s, true);
            }
        }
        for (size_t i = 0; i < created.size(); ++i) ShowItem(created[i], i + 1 == created.size());
    }
    SetCursor(oc);
    UpdateTrayTip();
    if (!failed.empty()) {
        std::wstring msg = T(L"열 수 없는 파일 ") + std::to_wstring(failed.size()) + T(L"개: ");
        for (size_t i = 0; i < failed.size() && i < 3; ++i) msg += (i ? L", " : L"") + failed[i];
        if (failed.size() > 3) msg += L" …";
        Notify(APP_NAME, msg, NIIF_WARNING);
    }
    PostMessageW(g_host, WM_APP_CHECKEXIT, 0, 0);
}

static void AddViaDialog(HWND owner) {
    auto files = AskOpenFiles(owner);
    if (!files.empty()) OpenPaths(files, true, CursorPt());
    else PostMessageW(g_host, WM_APP_CHECKEXIT, 0, 0);
}

// ---------------------------------------------------------------- export / clipboard
static Fmt FmtFromId(UINT id) {
    switch (id) {
        case ID_CONV_JPG: return Fmt::JPG;
        case ID_CONV_BMP: return Fmt::BMP;
        case ID_CONV_TIFF: return Fmt::TIFF;
        case ID_CONV_GIF: return Fmt::GIF;
        case ID_CONV_ICO: return Fmt::ICO;
        default: return Fmt::PNG;
    }
}
static std::wstring FilterFor(Fmt f) {
    switch (f) {
        case Fmt::JPG: return MakeFilter({{T(L"JPEG 이미지 (*.jpg)"), L"*.jpg;*.jpeg"}});
        case Fmt::BMP: return MakeFilter({{T(L"비트맵 (*.bmp)"), L"*.bmp"}});
        case Fmt::TIFF: return MakeFilter({{T(L"TIFF 이미지 (*.tif)"), L"*.tif;*.tiff"}});
        case Fmt::GIF: return MakeFilter({{T(L"GIF 이미지 (*.gif)"), L"*.gif"}});
        case Fmt::ICO: return MakeFilter({{T(L"아이콘 (*.ico)"), L"*.ico"}});
        default: return MakeFilter({{T(L"PNG 이미지 (*.png)"), L"*.png"}});
    }
}

static void ExportImage(Item* it, Fmt f, int w, int h, int quality) {
    std::wstring name = StemOf(it->path);
    if (it->video) {
        long t = (long)VideoTime(it->video);
        wchar_t b[32];
        swprintf(b, 32, L"_%02ldm%02lds", t / 60, t % 60);
        name += b;
    }
    if (w != TW(it) || h != TH(it)) name += L"_" + std::to_wstring(w) + L"x" + std::to_wstring(h);
    name += L"."; name += FmtExt(f);
    std::wstring out;
    std::wstring title = std::wstring(T(L"다른 형식으로 저장 — ")) + FmtName(f);
    if (!AskSavePath(it->hwnd, title, FilterFor(f), FmtExt(f), DirOf(it->path), name, out)) return;
    HCURSOR oc = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    Pixels img;
    bool ok = true;
    std::wstring err;
    if (it->vec) {
        ok = VecRenderFullT(it, w, h, img);  // vector: render at the target size, no upscaling blur
    } else {
        const Pixels& src = SourcePixels(it);
        if (src.empty()) { SetCursor(oc); MessageBoxW(it->hwnd, T(L"현재 장면을 가져오지 못했습니다."), APP_NAME, MB_ICONWARNING | MB_TOPMOST); return; }
        if (w == src.w && h == src.h) img = src;
        else ok = ScalePixels(src, w, h, img, 4);
    }
    if (ok) ok = SaveImage(img, out, f, quality, err);
    else err = T(L"크기 변경 실패");
    SetCursor(oc);
    if (ok) Notify(T(L"저장 완료"), FileNameOf(out) + L"  (" + std::to_wstring(w) + L"×" + std::to_wstring(h) + L")");
    else MessageBoxW(it->hwnd, (T(L"저장하지 못했습니다.\n") + err).c_str(), APP_NAME, MB_ICONERROR | MB_TOPMOST);
}

static void ExportCustom(Item* it) {
    ExportOptions opt;
    opt.fmt = Fmt::PNG;
    opt.width = TW(it);
    opt.height = TH(it);
    opt.quality = g_set.jpegQuality;
    g_modal++;
    bool ok = ShowExportDialog(it->hwnd, TW(it), TH(it), opt);
    g_modal--;
    if (!ok) return;
    if (opt.fmt == Fmt::JPG && opt.quality != g_set.jpegQuality) { g_set.jpegQuality = opt.quality; SaveSettings(); }
    ExportImage(it, opt.fmt, opt.width, opt.height, opt.quality);
}

// Pixels of one item for printing: the current orientation, at most maxW x maxH (vectors are re-rendered sharp).
static bool PrintPixels(HWND hwnd, int maxW, int maxH, Pixels& out) {
    Item* it = FindItem(hwnd);
    if (!it) return false;
    if (it->vec) return VecRenderFullT(it, maxW, maxH, out);
    const Pixels& src = SourcePixels(it);
    if (src.empty()) return false;
    if (src.w <= maxW && src.h <= maxH) { out = src; return true; }
    double f = std::min((double)maxW / src.w, (double)maxH / src.h);
    return ScalePixels(src, std::max(1, (int)std::lround(src.w * f)), std::max(1, (int)std::lround(src.h * f)), out, 3);
}
static void PrintItems(Item* it) {
    PrintRequest rq;
    rq.owner = it->hwnd;
    std::vector<Item*> order;  // bottom-most first, as stacked on screen
    if (g_items.size() > 1) {
        for (HWND h = GetTopWindow(nullptr); h; h = GetWindow(h, GW_HWNDNEXT))
            if (Item* o = FindItem(h)) order.push_back(o);
        std::reverse(order.begin(), order.end());
        for (auto* o : g_items)
            if (std::find(order.begin(), order.end(), o) == order.end()) order.push_back(o);
    } else {
        order.push_back(it);
    }
    for (auto* o : order) {
        PrintPiece p;
        if (order.size() > 1) { p.x = o->ix; p.y = o->iy; p.w = std::max(1, o->zw); p.h = std::max(1, o->zh); }
        else { p.w = TW(o); p.h = TH(o); }
        HWND h = o->hwnd;
        p.get = [h](int w, int hh, Pixels& out) { return PrintPixels(h, w, hh, out); };
        rq.pieces.push_back(std::move(p));
    }
    rq.docName = order.size() > 1 ? std::wstring(APP_NAME) + L" — " + std::to_wstring(order.size()) + T(L"장") : FileNameOf(it->path);
    // keep every image window still while the dialog is open
    std::vector<HWND> disabled;
    for (auto* o : g_items) if (o->hwnd != it->hwnd && IsWindowEnabled(o->hwnd)) { EnableWindow(o->hwnd, FALSE); disabled.push_back(o->hwnd); }
    g_modal++;
    bool printed = ShowPrintDialog(rq);
    g_modal--;
    for (HWND h : disabled) if (IsWindow(h)) EnableWindow(h, TRUE);
    if (printed) Notify(APP_NAME, T(L"인쇄를 보냈습니다."));
}

static void CompressImage(Item* it) {
    if (it->video || Is3DThumbExt(it->path)) return;
    if (it->video) { ShowToast(it, T(L"동영상은 지원하지 않습니다")); return; }
    CompressRequest req;
    req.owner = it->hwnd;
    req.pixels = &SourcePixels(it);
    req.srcPath = it->path;
    req.srcFmt = it->fmt;
    req.srcBytes = it->fileSize;
    req.jpegQuality = std::min(g_set.jpegQuality, 85);
    HWND hwnd = it->hwnd;
    req.setPreview = [hwnd](const Pixels* p, const std::wstring& label) {
        Item* t = FindItem(hwnd);
        if (!t) return;
        if (p) { t->preview = *p; t->previewLabel = label; }
        else { if (t->preview.empty() && t->previewLabel.empty()) return; t->preview = Pixels(); t->previewLabel.clear(); }
        InvalidateScaled(t);
        Render(t, true);
    };
    g_modal++;
    bool saved = ShowCompressDialog(req);
    g_modal--;
    if (saved) {
        if (HasExt(req.savedPath, L".jpg") || HasExt(req.savedPath, L".jpeg")) { g_set.jpegQuality = req.jpegQuality; SaveSettings(); }
        std::wstring msg = FileNameOf(req.savedPath) + L"  ·  " + FormatBytes(req.savedBytes);
        if (it->fileSize) msg += T(L"  (원본 ") + FormatBytes(it->fileSize) + L")";
        Notify(T(L"압축 저장 완료"), msg);
    }
}

// ---------------------------------------------------------------- rename (F2)
// Items in reading order: rows top to bottom, left to right inside a row.
static std::vector<Item*> ItemsInReadingOrder() {
    std::vector<Item*> v = g_items;
    std::sort(v.begin(), v.end(), [](Item* a, Item* b) { return a->y != b->y ? a->y < b->y : a->x < b->x; });
    std::vector<Item*> out;
    size_t i = 0;
    while (i < v.size()) {
        int rowBottom = v[i]->y + v[i]->h;
        size_t j = i + 1;
        while (j < v.size() && v[j]->y + v[j]->h / 2 < rowBottom) { rowBottom = std::max(rowBottom, v[j]->y + v[j]->h); ++j; }
        std::sort(v.begin() + i, v.begin() + j, [](Item* a, Item* b) { return a->x < b->x; });
        out.insert(out.end(), v.begin() + i, v.begin() + j);
        i = j;
    }
    return out;
}

// Re-arrange every image WITHOUT changing its size (e.g. after Ctrl+wheel):
// kind 0 = vertical column, 1 = horizontal row, 2 = grid. Keeps the on-screen order
// and centers the result where the group already is.
enum { AR_VERT = 0, AR_HORZ = 1, AR_GRID = 2 };
static void ArrangeKeepSize(int kind) {
    std::vector<Item*> items;
    for (auto* it : ItemsInReadingOrder()) if (!it->full) items.push_back(it);
    if (items.empty()) return;
    long l = LONG_MAX, t = LONG_MAX, r = LONG_MIN, b = LONG_MIN;
    for (auto* it : items) {
        l = std::min(l, (long)it->ix); t = std::min(t, (long)it->iy);
        r = std::max(r, (long)it->ix + it->zw); b = std::max(b, (long)it->iy + it->zh);
    }
    POINT center = {(l + r) / 2, (t + b) / 2};
    RECT wa = WorkAreaAt(center);
    const long waW = wa.right - wa.left, waH = wa.bottom - wa.top;
    const long gap = MulDiv(10, MonitorDpi(center), 96);
    const size_t n = items.size();
    std::vector<long> rx(n), ry(n);
    long W = 0, H = 0;
    auto layoutRows = [&](size_t cols, bool apply) {
        long y = 0, maxW = 0;
        std::vector<std::pair<size_t, size_t>> rows;
        for (size_t s0 = 0; s0 < n; s0 += cols) rows.push_back({s0, std::min(n, s0 + cols)});
        std::vector<long> rowW, rowH;
        for (auto& rw : rows) {
            long w = 0, h = 0;
            for (size_t k = rw.first; k < rw.second; ++k) { w += items[k]->zw; h = std::max(h, (long)items[k]->zh); }
            w += gap * (long)(rw.second - rw.first - 1);
            rowW.push_back(w); rowH.push_back(h);
            maxW = std::max(maxW, w);
        }
        long totalH = 0;
        for (long h : rowH) totalH += h;
        totalH += gap * (long)(rows.size() - 1);
        if (apply) {
            for (size_t q = 0; q < rows.size(); ++q) {
                long x = (maxW - rowW[q]) / 2;
                for (size_t k = rows[q].first; k < rows[q].second; ++k) {
                    rx[k] = x;
                    ry[k] = y + (rowH[q] - items[k]->zh) / 2;
                    x += items[k]->zw + gap;
                }
                y += rowH[q] + gap;
            }
        }
        W = maxW;
        H = totalH;
    };
    if (kind == AR_VERT) {
        long maxW = 0, y = 0;
        for (auto* it : items) maxW = std::max(maxW, (long)it->zw);
        for (size_t k = 0; k < n; ++k) { rx[k] = (maxW - items[k]->zw) / 2; ry[k] = y; y += items[k]->zh + gap; }
        W = maxW; H = y - gap;
    } else if (kind == AR_HORZ) {
        layoutRows(n, true);
    } else {
        // pick the column count whose overall shape best matches the screen, preferring layouts that fit
        size_t best = 1;
        double bestScore = 1e300;
        const double screenAspect = (double)waW / std::max(1L, waH);
        for (size_t c = 1; c <= n; ++c) {
            layoutRows(c, false);
            double aspect = (double)W / std::max(1L, H);
            double score = std::fabs(std::log(aspect / screenAspect));
            if (W > waW) score += 10.0 + (double)(W - waW) / waW;
            if (H > waH) score += 10.0 + (double)(H - waH) / waH;
            if (score < bestScore - 1e-9) { bestScore = score; best = c; }
        }
        layoutRows(best, true);
    }
    long ox = center.x - W / 2, oy = center.y - H / 2;
    // keep it on the screen when it fits
    ox = (W <= waW) ? std::max((long)wa.left, std::min(ox, (long)wa.right - W)) : (long)wa.left;
    oy = (H <= waH) ? std::max((long)wa.top, std::min(oy, (long)wa.bottom - H)) : (long)wa.top;
    for (size_t k = 0; k < n; ++k) SetGeometry(items[k], (int)(ox + rx[k]), (int)(oy + ry[k]), items[k]->scale, true);
}

// "Arrange as placed": keeps every size AND the layout the user made by hand (rows, columns,
// a big image next to a stack of small ones...), and only straightens it: equal gaps, no overlap,
// centered lines. The layout is read by cutting the group along empty bands, rows first
// (recursive XY-cut). Only the middle half of each image counts, so slight overlaps still separate.
struct TidyBox { Item* it; long x, y, w, h; };   // x,y: where it is now -> where it goes (relative)

static void TidyLayout(std::vector<TidyBox>& v, size_t a, size_t b, long gap, long& W, long& H) {
    if (b - a == 1) { v[a].x = v[a].y = 0; W = v[a].w; H = v[a].h; return; }
    for (int axis = 1; axis >= -1; --axis) {   // 1: cut into rows, 0: into columns, -1: no clean cut
        auto lo = [&](const TidyBox& t) { return axis == 1 ? t.y + t.h / 4 : t.x + t.w / 4; };
        auto hi = [&](const TidyBox& t) { return axis == 1 ? t.y + t.h - t.h / 4 : t.x + t.w - t.w / 4; };
        auto mid = [&](const TidyBox& t) { return axis == 1 ? t.y + t.h / 2 : t.x + t.w / 2; };
        std::vector<size_t> cuts{a};
        if (axis >= 0) {
            std::stable_sort(v.begin() + a, v.begin() + b, [&](const TidyBox& p, const TidyBox& q) { return lo(p) < lo(q); });
            long end = hi(v[a]);
            for (size_t k = a + 1; k < b; ++k) {
                if (lo(v[k]) >= end) cuts.push_back(k);
                end = std::max(end, hi(v[k]));
            }
            if (cuts.size() < 2) continue;
        } else {
            // a pile: line the images up along the direction they are spread the most
            long l = LONG_MAX, t = LONG_MAX, r = LONG_MIN, bt = LONG_MIN;
            for (size_t k = a; k < b; ++k) {
                l = std::min(l, v[k].x + v[k].w / 2); r = std::max(r, v[k].x + v[k].w / 2);
                t = std::min(t, v[k].y + v[k].h / 2); bt = std::max(bt, v[k].y + v[k].h / 2);
            }
            axis = (bt - t > r - l) ? 1 : 0;
            std::stable_sort(v.begin() + a, v.begin() + b, [&](const TidyBox& p, const TidyBox& q) { return mid(p) < mid(q); });
            for (size_t k = a + 1; k < b; ++k) cuts.push_back(k);
        }
        cuts.push_back(b);
        const size_t parts = cuts.size() - 1;
        std::vector<long> pw(parts), ph(parts);
        long cross = 0;
        for (size_t q = 0; q < parts; ++q) {
            TidyLayout(v, cuts[q], cuts[q + 1], gap, pw[q], ph[q]);
            cross = std::max(cross, axis == 1 ? pw[q] : ph[q]);
        }
        long pos = 0;
        for (size_t q = 0; q < parts; ++q) {
            long dx = axis == 1 ? (cross - pw[q]) / 2 : pos;
            long dy = axis == 1 ? pos : (cross - ph[q]) / 2;
            for (size_t k = cuts[q]; k < cuts[q + 1]; ++k) { v[k].x += dx; v[k].y += dy; }
            pos += (axis == 1 ? ph[q] : pw[q]) + gap;
        }
        if (axis == 1) { W = cross; H = pos - gap; } else { W = pos - gap; H = cross; }
        return;
    }
}

static void ArrangeTidy() {
    std::vector<TidyBox> v;
    for (auto* it : g_items) if (!it->full) v.push_back({it, it->ix, it->iy, it->zw, it->zh});
    if (v.size() < 2) return;
    long l = LONG_MAX, t = LONG_MAX, r = LONG_MIN, b = LONG_MIN;
    for (auto& e : v) {
        l = std::min(l, e.x); t = std::min(t, e.y);
        r = std::max(r, e.x + e.w); b = std::max(b, e.y + e.h);
    }
    POINT center = {(l + r) / 2, (t + b) / 2};
    RECT wa = WorkAreaAt(center);
    const long waW = wa.right - wa.left, waH = wa.bottom - wa.top;
    long W = 0, H = 0;
    TidyLayout(v, 0, v.size(), MulDiv(10, MonitorDpi(center), 96), W, H);
    long ox = center.x - W / 2, oy = center.y - H / 2;
    ox = (W <= waW) ? std::max((long)wa.left, std::min(ox, (long)wa.right - W)) : (long)wa.left;
    oy = (H <= waH) ? std::max((long)wa.top, std::min(oy, (long)wa.bottom - H)) : (long)wa.top;
    for (auto& e : v) SetGeometry(e.it, (int)(ox + e.x), (int)(oy + e.y), e.it->scale, true);
}

struct RenamePlan {
    std::vector<Item*> items;
    std::vector<std::wstring> targets;
    std::wstring error;
};

static RenamePlan PlanRename(Item* self, const std::wstring& base, bool all) {
    RenamePlan p;
    p.items = all ? ItemsInReadingOrder() : std::vector<Item*>{self};
    std::wstring name = base;
    while (!name.empty() && (name.back() == L' ' || name.back() == L'.')) name.pop_back();
    while (!name.empty() && name.front() == L' ') name.erase(name.begin());
    if (name.empty()) { p.error = T(L"새 이름을 입력하세요."); return p; }
    if (name.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos) { p.error = T(L"이름에 \\ / : * ? \" < > | 는 쓸 수 없습니다."); return p; }
    const size_t n = p.items.size();
    int digits = n >= 1000 ? (int)std::to_wstring(n).size() : 3;
    for (size_t k = 0; k < n; ++k) {
        Item* it = p.items[k];
        const wchar_t* ext = PathFindExtensionW(it->path.c_str());
        std::wstring stem = name;
        if (n > 1) {
            wchar_t num[16];
            swprintf(num, 16, L"%0*d", digits, (int)(k + 1));
            stem += num;
        }
        p.targets.push_back(JoinPath(DirOf(it->path), stem + (ext ? ext : L"")));
    }
    // conflicts with files that are not part of this rename
    for (size_t k = 0; k < n; ++k) {
        const std::wstring& t = p.targets[k];
        if (_wcsicmp(t.c_str(), p.items[k]->path.c_str()) == 0) continue;
        bool ours = false;
        for (auto* o : p.items) if (_wcsicmp(o->path.c_str(), t.c_str()) == 0) ours = true;
        if (!ours && GetFileAttributesW(t.c_str()) != INVALID_FILE_ATTRIBUTES) {
            p.error = std::wstring(T(L"같은 이름의 파일이 이미 있습니다: ")) + FileNameOf(t);
            return p;
        }
    }
    return p;
}

static bool ExecuteRename(const RenamePlan& p, std::wstring& err) {
    const size_t n = p.items.size();
    // videos keep their file open: close them during the rename, reopen afterwards
    std::vector<double> vtime(n, -1.0);
    std::vector<bool> vpaused(n, false);
    for (size_t k = 0; k < n; ++k)
        if (p.items[k]->video) {
            vtime[k] = VideoTime(p.items[k]->video);
            vpaused[k] = VideoPaused(p.items[k]->video);
            DetachVideo(p.items[k]);
        }
    // two phases (old -> temp -> final) so names can be swapped inside the set safely
    std::vector<std::wstring> temps(n);
    size_t done1 = 0;
    bool ok = true;
    DWORD tick = GetTickCount();
    for (; done1 < n; ++done1) {
        Item* it = p.items[done1];
        if (_wcsicmp(it->path.c_str(), p.targets[done1].c_str()) == 0 && it->path == p.targets[done1]) { temps[done1] = it->path; continue; }
        temps[done1] = JoinPath(DirOf(it->path), L".svrename_" + std::to_wstring(tick) + L"_" + std::to_wstring(done1));
        if (!MoveFileW(it->path.c_str(), temps[done1].c_str())) { ok = false; err = FileNameOf(it->path); break; }
    }
    size_t done2 = 0;
    if (ok) {
        for (; done2 < n; ++done2) {
            if (temps[done2] == p.items[done2]->path) continue;
            if (!MoveFileW(temps[done2].c_str(), p.targets[done2].c_str())) { ok = false; err = FileNameOf(p.targets[done2]); break; }
        }
    }
    if (!ok) {  // roll back everything that moved
        if (done1 < n) {  // failed in phase 1: only [0, done1) sit at temp names
            for (size_t k = 0; k < done1; ++k)
                if (temps[k] != p.items[k]->path) MoveFileW(temps[k].c_str(), p.items[k]->path.c_str());
        } else {           // failed in phase 2: [0, done2) already at targets, the rest at temps
            for (size_t k = 0; k < done2; ++k)
                if (temps[k] != p.items[k]->path) MoveFileW(p.targets[k].c_str(), temps[k].c_str());
            for (size_t k = 0; k < n; ++k)
                if (temps[k] != p.items[k]->path) MoveFileW(temps[k].c_str(), p.items[k]->path.c_str());
        }
    }
    for (size_t k = 0; k < n; ++k) {
        Item* it = p.items[k];
        std::wstring oldPath = it->path;
        if (ok) {
            it->path = p.targets[k];
            SetWindowTextW(it->hwnd, FileNameOf(it->path).c_str());
            it->folderCount = 0;
            if (oldPath != it->path) SHChangeNotify(SHCNE_RENAMEITEM, SHCNF_PATHW, oldPath.c_str(), it->path.c_str());
        }
        if (vtime[k] >= 0) {
            std::wstring verr;
            Video* v = VideoOpen(it->path, it->hwnd, WM_APP_VIDEOEVT, true, verr);
            if (v) {
                AttachVideo(it, v);
                VideoSeek(v, vtime[k]);
                if (vpaused[k]) VideoPause(v);
            }
        }
        Render(it, true);
    }
    return ok;
}

namespace renamedlg {
enum { IDC_NAME = 3001, IDC_ONE, IDC_ALL, IDC_LIST, IDC_STATUS };
struct State {
    Item* self;
    bool multi;
    bool done = false, accepted = false;
    std::wstring name;
    bool all = true;
    HFONT font = nullptr;
};
static void Refresh(HWND hwnd, State* st) {
    wchar_t buf[512] = {};
    GetDlgItemTextW(hwnd, IDC_NAME, buf, 512);
    st->name = buf;
    st->all = st->multi && IsDlgButtonChecked(hwnd, IDC_ALL) == BST_CHECKED;
    RenamePlan p = PlanRename(st->self, st->name, st->all);
    HWND lb = GetDlgItem(hwnd, IDC_LIST);
    SendMessageW(lb, WM_SETREDRAW, FALSE, 0);
    SendMessageW(lb, LB_RESETCONTENT, 0, 0);
    if (p.error.empty())
        for (size_t k = 0; k < p.items.size(); ++k) {
            std::wstring line = FileNameOf(p.items[k]->path) + L"   →   " + FileNameOf(p.targets[k]);
            SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)line.c_str());
        }
    SendMessageW(lb, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(lb, nullptr, TRUE);
    SetDlgItemTextW(hwnd, IDC_STATUS, p.error.c_str());
    EnableWindow(GetDlgItem(hwnd, IDOK), p.error.empty());
}
static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    State* st = (State*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            auto cs = (CREATESTRUCTW*)lp;
            st = (State*)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            int dpi = DpiOf(hwnd);
            auto S = [dpi](int v) { return MulDiv(v, dpi, 96); };
            st->font = CreateFontW(-MulDiv(9, dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Malgun Gothic");
            auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, DWORD ex = 0) {
                HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), hwnd, (HMENU)(INT_PTR)id, cs->hInstance, nullptr);
                SendMessageW(c, WM_SETFONT, (WPARAM)st->font, TRUE);
                return c;
            };
            mk(L"STATIC", T(L"바꿀 이름 (확장자는 그대로 유지됩니다)"), SS_LEFT, 16, 14, 400, 20, -1);
            HWND ed = mk(L"EDIT", st->name.c_str(), WS_TABSTOP | ES_AUTOHSCROLL, 16, 36, 400, 26, IDC_NAME, WS_EX_CLIENTEDGE);
            int y = 72;
            if (st->multi) {
                wchar_t allTxt[160];
                swprintf(allTxt, 160, T(L"열려 있는 모든 이미지 %d개  (이름 뒤에 001, 002… 번호)"), (int)g_items.size());
                HWND r1 = mk(L"BUTTON", allTxt, BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 16, y, 400, 22, IDC_ALL);
                mk(L"BUTTON", T(L"이 이미지만"), BS_AUTORADIOBUTTON, 16, y + 24, 400, 22, IDC_ONE);
                SendMessageW(r1, BM_SETCHECK, BST_CHECKED, 0);
                y += 54;
            }
            mk(L"STATIC", T(L"미리보기  (화면 순서: 위→아래, 왼쪽→오른쪽)"), SS_LEFT, 16, y, 400, 20, -1);
            mk(L"LISTBOX", L"", WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOSEL, 16, y + 22, 400, 150, IDC_LIST, WS_EX_CLIENTEDGE);
            mk(L"STATIC", L"", SS_LEFT, 16, y + 178, 400, 20, IDC_STATUS);
            mk(L"BUTTON", T(L"이름 바꾸기"), BS_DEFPUSHBUTTON | WS_TABSTOP, 230, y + 204, 90, 30, IDOK);
            mk(L"BUTTON", T(L"취소"), BS_PUSHBUTTON | WS_TABSTOP, 326, y + 204, 90, 30, IDCANCEL);
            Refresh(hwnd, st);
            SetFocus(ed);
            SendMessageW(ed, EM_SETSEL, 0, -1);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)wp;
            SetBkMode(dc, TRANSPARENT);
            if (st && (HWND)lp == GetDlgItem(hwnd, IDC_STATUS)) SetTextColor(dc, RGB(200, 40, 40));
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        case WM_COMMAND: {
            if (!st) break;
            int id = LOWORD(wp), code = HIWORD(wp);
            if ((id == IDC_NAME && code == EN_CHANGE) || ((id == IDC_ALL || id == IDC_ONE) && code == BN_CLICKED)) { Refresh(hwnd, st); return 0; }
            if (id == IDOK) { Refresh(hwnd, st); if (IsWindowEnabled(GetDlgItem(hwnd, IDOK))) { st->accepted = true; st->done = true; } return 0; }
            if (id == IDCANCEL) { st->done = true; return 0; }
            break;
        }
        case WM_CLOSE: if (st) st->done = true; return 0;
        case WM_DESTROY: if (st) { st->done = true; if (st->font) { DeleteObject(st->font); st->font = nullptr; } } return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
}  // namespace renamedlg

static void RenameItems(Item* it) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc = {sizeof(wc)};
        wc.lpfnWndProc = renamedlg::Proc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
        wc.lpszClassName = L"SmartViewerRenameDlg";
        wc.hIcon = LoadIconW(g_inst, MAKEINTRESOURCEW(1));
        RegisterClassExW(&wc);
        reg = true;
    }
    HWND owner = it->hwnd;
    renamedlg::State st;
    st.self = it;
    st.multi = g_items.size() > 1;
    st.name = StemOf(it->path);
    int dpi = DpiOf(owner);
    RECT rc = {0, 0, MulDiv(432, dpi, 96), MulDiv(st.multi ? 374 : 320, dpi, 96)};
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU, ex = WS_EX_DLGMODALFRAME | WS_EX_TOPMOST;
    AdjustWindowRectEx(&rc, style, FALSE, ex);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT wa = WorkAreaOf(owner);
    POINT c = CursorPt();
    int x = std::max((int)wa.left, std::min((int)c.x - w / 2, (int)(wa.right - w)));
    int y = std::max((int)wa.top, std::min((int)c.y - h / 3, (int)(wa.bottom - h)));
    HWND dlg = CreateWindowExW(ex, L"SmartViewerRenameDlg", T(L"이름 바꾸기"), style, x, y, w, h, owner, nullptr, g_inst, &st);
    if (!dlg) return;
    g_modal++;
    EnableWindow(owner, FALSE);
    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
    MSG msg;
    bool quit = false;
    while (!st.done) {
        BOOL r = GetMessageW(&msg, nullptr, 0, 0);
        if (r <= 0) { quit = true; break; }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { st.done = true; continue; }
        if (!IsDialogMessageW(dlg, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    EnableWindow(owner, TRUE);
    if (IsWindow(dlg)) DestroyWindow(dlg);
    g_modal--;
    if (quit) { PostQuitMessage(0); return; }
    if (!st.accepted || !FindItem(owner)) return;
    Item* self = FindItem(owner);
    SetForegroundWindow(owner);
    RenamePlan p = PlanRename(self, st.name, st.all);
    if (!p.error.empty()) { Notify(APP_NAME, p.error, NIIF_WARNING); return; }
    std::wstring err;
    HCURSOR oc = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    bool ok = ExecuteRename(p, err);
    SetCursor(oc);
    if (ok) {
        wchar_t b[128];
        swprintf(b, 128, T(L"%d개 파일의 이름을 바꿨습니다."), (int)p.items.size());
        Notify(T(L"이름 바꾸기"), b);
    } else {
        MessageBoxW(owner, (std::wstring(T(L"이름을 바꾸지 못해 원래대로 되돌렸습니다. 다른 프로그램에서 사용 중인지 확인하세요.\n")) + err).c_str(),
                    APP_NAME, MB_ICONWARNING | MB_TOPMOST);
    }
}

static void CopyToClipboard(Item* it) {
    const Pixels& src = SourcePixels(it);
    if (src.empty()) return;
    // CF_DIB (flattened on white) + "PNG" (keeps transparency)
    size_t pixBytes = (size_t)src.w * src.h * 4;
    HGLOBAL hDib = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + pixBytes);
    if (!hDib) return;
    auto* bih = (BITMAPINFOHEADER*)GlobalLock(hDib);
    memset(bih, 0, sizeof(*bih));
    bih->biSize = sizeof(*bih);
    bih->biWidth = src.w;
    bih->biHeight = src.h;  // bottom-up
    bih->biPlanes = 1;
    bih->biBitCount = 32;
    bih->biCompression = BI_RGB;
    bih->biSizeImage = (DWORD)pixBytes;
    uint32_t* dst = (uint32_t*)(bih + 1);
    for (int y = 0; y < src.h; ++y) {
        const uint32_t* s = &src.px[(size_t)(src.h - 1 - y) * src.w];
        uint32_t* d = dst + (size_t)y * src.w;
        for (int x = 0; x < src.w; ++x) {
            uint32_t p = s[x], a = p >> 24, inv = 255 - a;
            uint32_t b = std::min(255u, (p & 0xFF) + inv), g = std::min(255u, ((p >> 8) & 0xFF) + inv),
                     r = std::min(255u, ((p >> 16) & 0xFF) + inv);
            d[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
    GlobalUnlock(hDib);
    std::vector<BYTE> png;
    HGLOBAL hPng = nullptr;
    if (EncodePng(src, png)) {
        hPng = GlobalAlloc(GMEM_MOVEABLE, png.size());
        if (hPng) { memcpy(GlobalLock(hPng), png.data(), png.size()); GlobalUnlock(hPng); }
    }
    if (OpenClipboard(it->hwnd)) {
        EmptyClipboard();
        SetClipboardData(CF_DIB, hDib);
        if (hPng) SetClipboardData(RegisterClipboardFormatW(L"PNG"), hPng);
        CloseClipboard();
        Notify(APP_NAME, T(L"이미지를 클립보드에 복사했습니다."));
    } else {
        GlobalFree(hDib);
        if (hPng) GlobalFree(hPng);
    }
}

static void OpenFileLocation(Item* it) {
    PIDLIST_ABSOLUTE pidl = ILCreateFromPathW(it->path.c_str());
    if (pidl) {
        SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0);
        ILFree(pidl);
    }
}

static std::wstring ManualPath() {
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return JoinPath(DirOf(exe), L"SmartViewer_사용설명서.pdf");
}
static void OpenManual() {
    std::wstring m = ManualPath();
    if (!FileExists(m) || (INT_PTR)ShellExecuteW(nullptr, L"open", m.c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32)
        Notify(APP_NAME, T(L"사용설명서(PDF)를 찾을 수 없습니다. 설치 폴더를 확인해 주세요."), NIIF_WARNING);
}

static void OpenDefaultAppsSettings() {
    // Windows 10/11 require the user to confirm default apps in Settings.
    if ((INT_PTR)ShellExecuteW(nullptr, L"open", L"ms-settings:defaultapps?registeredAppUser=Smart%20Viewer", nullptr,
                               nullptr, SW_SHOWNORMAL) <= 32)
        ShellExecuteW(nullptr, L"open", L"ms-settings:defaultapps", nullptr, nullptr, SW_SHOWNORMAL);
}

struct Shortcut { const wchar_t* key; const wchar_t* desc; };
static const Shortcut kMouseKeys[] = {
    {L"휠", L"커서 위치 기준 확대 / 축소"},
    {L"Ctrl + 휠", L"위로: 이전 이미지 / 아래로: 다음 이미지"},
    {L"Shift + 휠", L"모든 이미지를 전체 중심 기준으로 함께 확대 / 축소"},
    {L"Shift + 휠 버튼 드래그", L"모든 이미지 함께 이동"},
    {L"휠 버튼 드래그", L"이 이미지만 이동"},
    {L"Alt + 휠", L"투명도"},
    {L"드래그", L"이미지 이동 (확대 중이면 화면 안에서 이동)"},
    {L"Ctrl + 드래그", L"모든 이미지 함께 이동"},
    {L"더블클릭", L"100% ↔ 화면에 맞춤"},
    {L"뒤로 / 앞으로 버튼", L"폴더의 이전 / 다음 이미지"},
    {L"파일 끌어다 놓기", L"이미지 추가"},
    {L"작업 표시줄 아이콘 클릭", L"모든 이미지 맨 앞으로"},
    {L"작업 표시줄 아이콘 오른쪽 클릭", L"항상 위에 표시 · 자동 정렬 · 열기 · 모두 닫기"},
    {L"동영상 클릭 / 하단 막대", L"재생·일시정지 / 원하는 위치로 이동"},
    {L"드래그  (3D 모델)", L"돌려 보기 (더블클릭: 처음 시점)"},
    {L"자막 파일 끌어다 놓기", L"동영상에 자막 불러오기"},
};
static const Shortcut kKeyboardKeys[] = {
    {L"← / →", L"폴더의 이전 / 다음 이미지 (PgUp / PgDn)"},
    {L"Home / End", L"폴더의 첫 / 마지막 이미지"},
    {L"Ctrl + Alt + Space", L"어디서든 모든 이미지 맨 앞으로"},
    {L"Shift + F", L"전체 화면 보기 / 종료 (F11)"},
    {L"+ / −", L"이 이미지 확대 / 축소"},
    {L"Ctrl + (+ / −)", L"모든 이미지 함께 확대 / 축소"},
    {L"1  또는  Ctrl + 0", L"100% (원본 크기)"},
    {L"F", L"화면에 맞춤"},
    {L"R / L", L"오른쪽 / 왼쪽 90° 회전"},
    {L"H / V", L"좌우 / 상하 반전"},
    {L"A", L"자동 정렬 (화면에 맞춰 크기 조절)"},
    {L"Ctrl + Shift + V / H / G", L"수직 / 수평 / 그리드 정렬 (현재 크기 유지)"},
    {L"Ctrl + Shift + Alt + X", L"지금 배치대로 정렬 (크기 · 배치 유지, 간격만 맞춤)"},
    {L"T", L"항상 위에 표시 켜기 / 끄기"},
    {L"Ctrl + 방향키", L"1px 이동 (Ctrl+Shift: 10px)"},
    {L"Ctrl + O", L"이미지 추가"},
    {L"Ctrl + C", L"이미지 복사"},
    {L"Ctrl + E", L"크기·형식 지정하여 저장"},
    {L"Ctrl + P", L"인쇄 (한 장: 크기 조절 / 여러 장: 화면 구성 그대로)"},
    {L"Ctrl + V", L"클립보드 이미지 붙여넣기 (웹에서 '이미지 복사' 한 것)"},
    {L"Ctrl + Shift + Alt + V", L"어디서든 클립보드 이미지를 Smart Viewer로 (꺼져 있어도)"},
    {L"Ctrl + Q", L"용량 줄이기 (압축 미리보기)"},
    {L"Ctrl + S / Ctrl + L", L"세션 저장 / 불러오기"},
    {L"Esc", L"닫기 (전체 화면에서는 전체 화면 종료)"},
    {L"Ctrl + W / Ctrl + Shift + W", L"닫기 / 모두 닫기"},
    {L"F2", L"이름 바꾸기 (여러 장은 001, 002… 번호)"},
    {L"F1", L"도움말"},
    {L"← / →  (AI · PDF)", L"이전 / 다음 페이지, 끝나면 다음 파일"},
    {L"B  (AI · PDF)", L"배경 투명 ↔ 흰색"},
    {L"Space", L"동영상 재생 / 일시정지"},
    {L"S", L"자막 보기 ↔ 끄기"},
    {L"W  (3D 모델)", L"와이어프레임 함께 보기"},
    {L"Shift + ← / →", L"동영상 5초 뒤로 / 앞으로"},
    {L", / .", L"동영상 이전 / 다음 프레임"},
    {L"↑ / ↓  ·  M", L"동영상 볼륨  ·  소리 끄기"},
    {L"[ / ]", L"동영상 재생 속도"},
};

// ---------------------------------------------------------------- update
static UpdInfo g_upd;            // the newest release, when it is newer than this program
static bool g_updBusy = false;   // an installer download is running

static bool UpdAvailable() { return g_upd.ok && UpdCompare(g_upd.version, APP_VERSION) > 0; }
static int UpdBox(const std::wstring& text, UINT flags) {
    g_modal++;
    int r = MessageBoxW(nullptr, text.c_str(), APP_NAME, flags | MB_TOPMOST | MB_SETFOREGROUND);
    g_modal--;
    return r;
}
static void UpdOpenPage() { ShellExecuteW(nullptr, L"open", UPD_PAGE_URL, nullptr, nullptr, SW_SHOWNORMAL); }

static void AppendUpdateMenu(HMENU parent) {
    HMENU u = CreatePopupMenu();
    if (UpdAvailable())
        AppendMenuW(u, MF_STRING | (g_updBusy ? MF_GRAYED : 0), ID_UPD_INSTALL, (std::wstring(T(L"새 버전 설치…")) + L"  (" + g_upd.version + L")").c_str());
    AppendMenuW(u, MF_STRING, ID_UPD_CHECK, T(L"지금 업데이트 확인"));
    AppendMenuW(u, MF_STRING | (g_set.updateCheck ? MF_CHECKED : 0), ID_UPD_AUTO, T(L"하루에 한 번 자동으로 확인"));
    AppendMenuW(u, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(u, MF_STRING | MF_GRAYED, ID_KEYS_INFO, (std::wstring(T(L"현재 버전")) + L"  " + APP_VERSION).c_str());
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)u, UpdAvailable() ? T(L"업데이트 — 새 버전 있음") : T(L"업데이트"));
}

// Asks, then downloads the installer in the background. Without an installer that can be checked
// (no SHA-256 from GitHub, or only a zip) the release page is opened instead.
static void UpdInstall() {
    if (!UpdAvailable() || g_updBusy) return;
    if (g_upd.exeUrl.empty()) {
        if (UpdBox(std::wstring(T(L"새 버전: ")) + g_upd.version + L"\n" + T(L"이 버전은 프로그램 안에서 설치할 수 없습니다. 내려받기 페이지를 열까요?"), MB_ICONINFORMATION | MB_OKCANCEL) == IDOK)
            UpdOpenPage();
        return;
    }
    if (UpdBox(std::wstring(T(L"새 버전: ")) + g_upd.version + L"\n" + T(L"내려받아 설치할까요? 설치가 시작되면 열려 있는 창은 닫힙니다."), MB_ICONQUESTION | MB_OKCANCEL) != IDOK)
        return;
    g_updBusy = true;
    g_modal++;   // keeps the program alive until the download answers
    Notify(APP_NAME, T(L"새 버전을 내려받는 중…"));
    UpdDownloadAsync(g_host, WM_APP_UPDATEDL, g_upd, JoinPath(g_dataDir, L"update"));
}

static void OnUpdateChecked(bool manual, UpdInfo* info) {
    std::unique_ptr<UpdInfo> hold(info);
    if (!info->ok) {
        if (manual) UpdBox(T(L"업데이트를 확인하지 못했습니다. 인터넷 연결을 확인하세요."), MB_ICONWARNING);
        return;
    }
    g_set.lastCheck = (long long)time(nullptr);
    SaveSettings();
    if (UpdCompare(info->version, APP_VERSION) <= 0) {
        if (manual) UpdBox(std::wstring(T(L"최신 버전을 쓰고 있습니다.")) + L"  (" + APP_VERSION + L")", MB_ICONINFORMATION);
        return;
    }
    g_upd = *info;
    if (manual) UpdInstall();
    else Notify(APP_NAME, std::wstring(T(L"새 버전이 나왔습니다: ")) + g_upd.version + L"\n" + T(L"메뉴 → 업데이트 → 새 버전 설치"));
}

static void OnUpdateDownloaded(std::wstring* path) {
    std::unique_ptr<std::wstring> hold(path);
    g_updBusy = false;
    g_modal--;
    if (path->empty()) {
        if (UpdBox(T(L"설치 파일을 받지 못했거나 파일 확인에 실패했습니다. 내려받기 페이지를 열까요?"), MB_ICONWARNING | MB_OKCANCEL) == IDOK) UpdOpenPage();
    } else if ((INT_PTR)ShellExecuteW(nullptr, L"open", path->c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32) {
        UpdBox(T(L"설치 파일을 실행하지 못했습니다."), MB_ICONWARNING);
    }
    PostMessageW(g_host, WM_APP_CHECKEXIT, 0, 0);
}

static void AppendShortcutMenu(HMENU parent) {
    HMENU k = CreatePopupMenu();
    AppendMenuW(k, MF_STRING | MF_GRAYED, ID_KEYS_INFO, T(L"── 마우스 ──"));
    for (auto& e : kMouseKeys) AppendMenuW(k, MF_STRING | MF_DISABLED, ID_KEYS_INFO, (std::wstring(T(e.desc)) + L"\t" + T(e.key)).c_str());
    AppendMenuW(k, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(k, MF_STRING | MF_GRAYED, ID_KEYS_INFO, T(L"── 키보드 ──"));
    for (auto& e : kKeyboardKeys) AppendMenuW(k, MF_STRING | MF_DISABLED, ID_KEYS_INFO, (std::wstring(T(e.desc)) + L"\t" + T(e.key)).c_str());
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)k, T(L"단축키 안내"));
}

// Zoom every image on the board together around the center of the whole group.
static void GroupZoom(double k) {
    std::vector<Item*> items;
    for (auto* it : g_items) if (!it->full) items.push_back(it);
    if (items.empty()) return;
    double l = 1e18, t = 1e18, r = -1e18, b = -1e18, kmin = 0, kmax = 1e18;
    for (auto* it : items) {
        l = std::min(l, (double)it->ix); t = std::min(t, (double)it->iy);
        r = std::max(r, (double)it->ix + it->zw); b = std::max(b, (double)it->iy + it->zh);
        kmax = std::min(kmax, kMaxScale / it->scale);
        kmin = std::max(kmin, MinScale(it) / it->scale);
    }
    k = std::max(kmin, std::min(kmax, k));  // keep the group's proportions intact at the limits
    if (std::fabs(k - 1.0) < 1e-6) return;
    const double cx = (l + r) / 2, cy = (t + b) / 2;
    for (auto* it : items) {
        double ocx = it->ix + it->zw / 2.0, ocy = it->iy + it->zh / 2.0;
        double ns = it->scale * k;
        double nzw = TW(it) * ns, nzh = TH(it) * ns;
        double ncx = cx + (ocx - cx) * k, ncy = cy + (ocy - cy) * k;
        SetGeometry(it, (int)std::lround(ncx - nzw / 2), (int)std::lround(ncy - nzh / 2), ns, false);
    }
}

static void ShowHelp(HWND owner) {
    std::wstring text = std::wstring(L"Smart Viewer ") + APP_VERSION + L"\n" + L"Made by  하늘이고싶다  ·  joycg@naver.com\n\n";
    text += T(L"마우스");
    text += L"\n";
    for (auto& e : kMouseKeys) { text += L"  "; text += T(e.key); text += L"  —  "; text += T(e.desc); text += L"\n"; }
    text += L"\n";
    text += T(L"키보드");
    text += L"\n";
    for (auto& e : kKeyboardKeys) { text += L"  "; text += T(e.key); text += L"  —  "; text += T(e.desc); text += L"\n"; }
    text += L"\n";
    text += T(L"세션 파일(.svs)을 더블클릭하면 저장된 배치 그대로 다시 열립니다.");
    text += L"\n";
    text += T(L"여러 동영상을 띄우면 마지막으로 클릭한 동영상만 소리가 납니다.");
    g_modal++;
    MessageBoxW(owner, text.c_str(), T(L"Smart Viewer 도움말"), MB_ICONINFORMATION | MB_TOPMOST);
    g_modal--;
}

static void SaveSessionDialog(HWND owner) {
    if (g_items.empty()) return;
    CreateDirectoryW(SessionsDir().c_str(), nullptr);
    std::wstring out;
    if (!AskSavePath(owner, T(L"세션 저장 (현재 이미지 배치·크기·회전 상태)"),
                     MakeFilter({{T(L"Smart Viewer 세션 (*.svs)"), L"*.svs"}}), L"svs", SessionsDir(), DefaultSessionName(), out))
        return;
    if (SaveSessionTo(out)) {
        AddRecent(out);
        Notify(T(L"세션 저장 완료"), FileNameOf(out) + T(L"  — 이미지 ") + std::to_wstring(g_items.size()) + T(L"개"));
    } else {
        MessageBoxW(owner, T(L"세션을 저장하지 못했습니다."), APP_NAME, MB_ICONERROR | MB_TOPMOST);
    }
}

static void LoadSessionDialog(HWND owner) {
    CreateDirectoryW(SessionsDir().c_str(), nullptr);
    std::vector<wchar_t> buf(4096, 0);
    std::wstring filter = MakeFilter({{T(L"Smart Viewer 세션 (*.svs)"), L"*.svs"}});
    std::wstring dir = SessionsDir();
    OPENFILENAMEW ofn = {sizeof(ofn)};
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = (DWORD)buf.size();
    ofn.lpstrInitialDir = dir.c_str();
    ofn.lpstrTitle = T(L"세션 불러오기");
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    g_modal++;
    BOOL ok = GetOpenFileNameW(&ofn);
    g_modal--;
    if (ok) LoadSession(buf.data());
    else PostMessageW(g_host, WM_APP_CHECKEXIT, 0, 0);
}

// ---------------------------------------------------------------- menus
static void AppendRecentMenu(HMENU parent) {
    HMENU rec = CreatePopupMenu();
    if (g_set.recent.empty()) {
        AppendMenuW(rec, MF_STRING | MF_GRAYED, 0, T(L"(없음)"));
    } else {
        for (size_t i = 0; i < g_set.recent.size() && i < 8; ++i) {
            std::wstring label = L"&" + std::to_wstring(i + 1) + L"  " + StemOf(g_set.recent[i]);
            AppendMenuW(rec, MF_STRING | (FileExists(g_set.recent[i]) ? 0 : MF_GRAYED), ID_RECENT_BASE + (UINT)i, label.c_str());
        }
    }
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)rec, T(L"최근 세션"));
}

static HMENU BuildItemMenu(Item* it) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, ID_LANG_KO, L"한국어");
    AppendMenuW(m, MF_STRING, ID_LANG_EN, L"English");
    CheckMenuRadioItem(m, ID_LANG_KO, ID_LANG_EN, g_lang == 1 ? ID_LANG_EN : ID_LANG_KO, MF_BYCOMMAND);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    wchar_t head[300];
    std::wstring nm = FileNameOf(it->path);
    if (nm.size() > 40) nm = nm.substr(0, 38) + L"…";
    if (it->vec)
        swprintf(head, 300, L"%ls   (%d×%d pt · %ls · p %d/%d · %ls)", nm.c_str(), TW(it), TH(it), it->fmt.c_str(),
                 VecPage(it->vec) + 1, VecPageCount(it->vec), PctText(it->scale).c_str());
    else if (it->video)
        swprintf(head, 300, L"%ls   (%d×%d · %ls · %ls / %ls)", nm.c_str(), TW(it), TH(it), it->fmt.c_str(),
                 FmtTime(VideoTime(it->video)).c_str(), FmtTime(VideoDuration(it->video)).c_str());
    else
        swprintf(head, 300, L"%ls   (%d×%d · %ls · %ls)", nm.c_str(), TW(it), TH(it), it->fmt.c_str(), PctText(it->scale).c_str());
    AppendMenuW(m, MF_STRING | MF_GRAYED, ID_HEADER, head);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    UpdateFolderPos(it);
    bool canNav = it->folderCount > 1 || (it->folderCount == 1 && it->folderIdx < 0);
    wchar_t pos[64] = L"";
    if (it->folderIdx >= 0) swprintf(pos, 64, L"   (%d / %d)", it->folderIdx + 1, it->folderCount);
    AppendMenuW(m, MF_STRING | (canNav ? 0 : MF_GRAYED), ID_PREV, (std::wstring(T(L"◀  이전 이미지")) + pos + L"\t←").c_str());
    AppendMenuW(m, MF_STRING | (canNav ? 0 : MF_GRAYED), ID_NEXT, T(L"다음 이미지  ▶\t→"));
    if (it->vec) {
        if (VecPageCount(it->vec) > 1) {
            wchar_t pg[80];
            swprintf(pg, 80, T(L"◀  이전 페이지   (%d / %d)"), VecPage(it->vec) + 1, VecPageCount(it->vec));
            AppendMenuW(m, MF_STRING | (VecPage(it->vec) > 0 ? 0 : MF_GRAYED), ID_PG_PREV, pg);
            AppendMenuW(m, MF_STRING | (VecPage(it->vec) + 1 < VecPageCount(it->vec) ? 0 : MF_GRAYED), ID_PG_NEXT, T(L"다음 페이지  ▶"));
        }
        if (VecIsModel(it->vec)) {
            HMENU v3 = CreatePopupMenu();
            bool trunc = false;
            std::wstring info = VecModelInfo(it->vec, &trunc);
            AppendMenuW(v3, MF_STRING | MF_GRAYED, ID_HEADER, info.c_str());
            AppendMenuW(v3, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(v3, MF_STRING, ID_M_RESET, T(L"처음 시점으로\t더블클릭"));
            AppendMenuW(v3, MF_STRING, ID_M_FRONT, T(L"앞에서 보기"));
            AppendMenuW(v3, MF_STRING, ID_M_SIDE, T(L"옆에서 보기"));
            AppendMenuW(v3, MF_STRING, ID_M_TOP, T(L"위에서 보기"));
            AppendMenuW(v3, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(v3, MF_STRING | (VecWire(it->vec) ? MF_CHECKED : 0), ID_M_WIRE, T(L"와이어프레임 함께 보기\tW"));
            AppendMenuW(v3, MF_STRING | (it->vecTransparent ? MF_CHECKED : 0), ID_VEC_BG, T(L"배경 투명 (끄면 스튜디오 배경)\tB"));
            AppendMenuW(v3, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(v3, MF_STRING | MF_GRAYED, ID_HEADER, T(L"드래그: 회전  ·  휠: 확대  ·  휠 버튼 / Alt+드래그: 창 이동"));
            AppendMenuW(m, MF_POPUP, (UINT_PTR)v3, T(L"3D 보기"));
        } else {
            AppendMenuW(m, MF_STRING | (it->vecTransparent ? MF_CHECKED : 0), ID_VEC_BG, T(L"배경 투명 (끄면 흰 배경)\tB"));
        }
    }
    if (IsMaxFile(it->path)) AppendMenuW(m, MF_STRING, ID_M_OPENMAX, T(L"3ds Max로 열기"));
    if (it->video) {
        HMENU v = CreatePopupMenu();
        AppendMenuW(v, MF_STRING, ID_V_PLAY, VideoPaused(it->video) ? T(L"재생\tSpace / 클릭") : T(L"일시정지\tSpace / 클릭"));
        AppendMenuW(v, MF_STRING, ID_V_BACK, T(L"5초 뒤로\tShift+←"));
        AppendMenuW(v, MF_STRING, ID_V_FWD, T(L"5초 앞으로\tShift+→"));
        AppendMenuW(v, MF_STRING, ID_V_STEPB, T(L"이전 프레임\t,"));
        AppendMenuW(v, MF_STRING, ID_V_STEPF, T(L"다음 프레임\t."));
        AppendMenuW(v, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(v, MF_STRING | (VideoLoop(it->video) ? MF_CHECKED : 0), ID_V_LOOP, T(L"반복 재생"));
        AppendMenuW(v, MF_STRING | (it->userMuted ? MF_CHECKED : 0) | (VideoHasAudio(it->video) ? 0 : MF_GRAYED), ID_V_MUTE, T(L"소리 끄기\tM"));
        HMENU vol = CreatePopupMenu();
        int curVol = (int)std::lround(VideoVolume(it->video) * 100);
        AppendMenuW(vol, MF_STRING | (curVol == 100 ? MF_CHECKED : 0), ID_V_VOL100, L"100%");
        AppendMenuW(vol, MF_STRING | (curVol == 75 ? MF_CHECKED : 0), ID_V_VOL75, L"75%");
        AppendMenuW(vol, MF_STRING | (curVol == 50 ? MF_CHECKED : 0), ID_V_VOL50, L"50%");
        AppendMenuW(vol, MF_STRING | (curVol == 25 ? MF_CHECKED : 0), ID_V_VOL25, L"25%");
        AppendMenuW(v, MF_POPUP | (VideoHasAudio(it->video) ? 0 : MF_GRAYED), (UINT_PTR)vol, T(L"볼륨  (↑ / ↓)"));
        HMENU rate = CreatePopupMenu();
        double cr = VideoRate(it->video);
        for (int i = 0; i < 7; ++i) {
            wchar_t b[24];
            swprintf(b, 24, L"%g×", kRates[i]);
            AppendMenuW(rate, MF_STRING | (std::fabs(cr - kRates[i]) < 0.01 ? MF_CHECKED : 0), ID_V_RATE_BASE + i, b);
        }
        AppendMenuW(v, MF_POPUP, (UINT_PTR)rate, T(L"재생 속도  ( [ / ] )"));
        AppendMenuW(m, MF_POPUP, (UINT_PTR)v, T(L"동영상 재생"));
        HMENU sm = CreatePopupMenu();
        std::wstring sname = it->subs ? FileNameOf(SubPath(it->subs)) : std::wstring(T(L"자막 없음 — 같은 폴더에 같은 이름의 자막이 없습니다"));
        AppendMenuW(sm, MF_STRING | MF_GRAYED, ID_HEADER, sname.c_str());
        AppendMenuW(sm, MF_SEPARATOR, 0, nullptr);
        UINT has = it->subs ? 0 : MF_GRAYED;
        AppendMenuW(sm, MF_STRING | has | MFT_RADIOCHECK | ((it->subs && it->subsOn) ? MF_CHECKED : 0), ID_SUB_ON, T(L"자막 보기\tS"));
        AppendMenuW(sm, MF_STRING | has | MFT_RADIOCHECK | ((it->subs && !it->subsOn) ? MF_CHECKED : 0), ID_SUB_OFF, T(L"자막 끄기\tS"));
        AppendMenuW(sm, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(sm, MF_STRING, ID_SUB_LOAD, T(L"자막 불러오기…"));
        AppendMenuW(sm, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(sm, MF_STRING | has, ID_SUB_EARLY, T(L"싱크: 자막 0.5초 빠르게"));
        AppendMenuW(sm, MF_STRING | has, ID_SUB_LATE, T(L"싱크: 자막 0.5초 늦게"));
        wchar_t off[64];
        swprintf(off, 64, T(L"싱크 원래대로  (현재 %+.1f초)"), SubOffset(it->subs));
        AppendMenuW(sm, MF_STRING | ((it->subs && SubOffset(it->subs) != 0) ? 0 : MF_GRAYED), ID_SUB_RESET, off);
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sm, T(L"자막"));
    }
    AppendMenuW(m, MF_STRING | (it->full ? MF_CHECKED : 0), ID_FULL, it->full ? T(L"전체 화면 종료\tShift+F / Esc") : T(L"전체 화면으로 보기\tShift+F"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, ID_ADD, T(L"이미지 추가…\tCtrl+O"));
    AppendMenuW(m, MF_STRING, ID_PASTE, T(L"클립보드 이미지 붙여넣기\tCtrl+V"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);

    HMENU z = CreatePopupMenu();
    struct { UINT id; const wchar_t* t; double s; } zs[] = {
        {ID_Z25, L"25%", 0.25}, {ID_Z50, L"50%", 0.5}, {ID_Z75, L"75%", 0.75}, {ID_Z100, T(L"100% (원본)\t1"), 1.0},
        {ID_Z150, L"150%", 1.5}, {ID_Z200, L"200%", 2.0}, {ID_Z300, L"300%", 3.0}};
    for (auto& e : zs) AppendMenuW(z, MF_STRING | (std::fabs(it->scale - e.s) < 0.004 ? MF_CHECKED : 0), e.id, e.t);
    AppendMenuW(z, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(z, MF_STRING, ID_ZFIT, T(L"화면에 맞춤\tF"));
    AppendMenuW(z, MF_STRING, ID_ZIN, T(L"확대\t+ / 휠"));
    AppendMenuW(z, MF_STRING, ID_ZOUT, T(L"축소\t− / 휠"));
    AppendMenuW(z, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(z, MF_STRING | (it->full ? MF_GRAYED : 0), ID_GZIN, T(L"모든 이미지 함께 확대\tShift+휠 / Ctrl++"));
    AppendMenuW(z, MF_STRING | (it->full ? MF_GRAYED : 0), ID_GZOUT, T(L"모든 이미지 함께 축소\tShift+휠 / Ctrl+−"));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)z, T(L"크기 변경"));

    HMENU r = CreatePopupMenu();
    AppendMenuW(r, MF_STRING, ID_ROT_R, T(L"오른쪽으로 90° 회전\tR"));
    AppendMenuW(r, MF_STRING, ID_ROT_L, T(L"왼쪽으로 90° 회전\tL"));
    AppendMenuW(r, MF_STRING, ID_ROT_180, T(L"180° 회전"));
    AppendMenuW(r, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(r, MF_STRING | (it->fh ? MF_CHECKED : 0), ID_FLIP_H, T(L"좌우 반전\tH"));
    AppendMenuW(r, MF_STRING | (it->fv ? MF_CHECKED : 0), ID_FLIP_V, T(L"상하 반전\tV"));
    AppendMenuW(r, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(r, MF_STRING | ((it->rot || it->fh || it->fv) ? 0 : MF_GRAYED), ID_ROT_RESET, T(L"원래 방향으로"));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)r, T(L"회전 / 반전"));

    HMENU c = CreatePopupMenu();
    AppendMenuW(c, MF_STRING, ID_CONV_PNG, T(L"PNG로 저장…  (투명 유지)"));
    AppendMenuW(c, MF_STRING, ID_CONV_JPG, T(L"JPG로 저장…"));
    AppendMenuW(c, MF_STRING, ID_CONV_BMP, T(L"BMP로 저장…"));
    AppendMenuW(c, MF_STRING, ID_CONV_TIFF, T(L"TIFF로 저장…"));
    AppendMenuW(c, MF_STRING, ID_CONV_GIF, T(L"GIF로 저장…"));
    AppendMenuW(c, MF_STRING, ID_CONV_ICO, T(L"ICO(아이콘)로 저장…"));
    AppendMenuW(c, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(c, MF_STRING, ID_CONV_CUSTOM, T(L"크기·형식 지정하여 저장…\tCtrl+E"));
    AppendMenuW(c, MF_STRING, ID_COMPRESS, T(L"용량 줄이기 (압축률 조절)…\tCtrl+Q"));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)c, it->video ? T(L"현재 장면을 이미지로 저장") : T(L"이미지 형식 변경"));
    AppendMenuW(m, MF_STRING | ((it->video || Is3DThumbExt(it->path)) ? MF_GRAYED : 0), ID_COMPRESS, T(L"용량 줄이기 — 압축 미리보기…\tCtrl+Q"));
    AppendMenuW(m, MF_STRING, ID_PRINT, g_items.size() > 1 ? T(L"인쇄하기 (여러 장 구성)…\tCtrl+P") : T(L"인쇄하기…\tCtrl+P"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);

    AppendMenuW(m, MF_STRING | (g_set.topmost ? MF_CHECKED : 0), ID_TOPMOST, T(L"항상 위에 표시\tT"));
    HMENU o = CreatePopupMenu();
    struct { UINT id; const wchar_t* t; int v; } ops[] = {
        {ID_OP100, L"100%", 255}, {ID_OP90, L"90%", 230}, {ID_OP75, L"75%", 191}, {ID_OP50, L"50%", 128}, {ID_OP30, L"30%", 77}};
    for (auto& e : ops) AppendMenuW(o, MF_STRING | (std::abs((int)it->opacity - e.v) <= 3 ? MF_CHECKED : 0), e.id, e.t);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)o, T(L"투명도  (Alt+휠)"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);

    AppendMenuW(m, MF_STRING | (g_items.size() > 0 ? 0 : MF_GRAYED), ID_ARRANGE, T(L"자동 정렬 (화면에 맞춰 크기 조절)\tA"));
    {
        HMENU ar = CreatePopupMenu();
        AppendMenuW(ar, MF_STRING, ID_AR_VERT, T(L"수직 정렬\tCtrl+Shift+V"));
        AppendMenuW(ar, MF_STRING, ID_AR_HORZ, T(L"수평 정렬\tCtrl+Shift+H"));
        AppendMenuW(ar, MF_STRING, ID_AR_GRID, T(L"그리드 정렬\tCtrl+Shift+G"));
        AppendMenuW(ar, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(ar, MF_STRING, ID_AR_TIDY, T(L"지금 배치대로 정렬\tCtrl+Shift+Alt+X"));
        AppendMenuW(m, MF_POPUP | (g_items.size() > 1 ? 0 : MF_GRAYED), (UINT_PTR)ar, T(L"정렬 (현재 크기 유지)"));
    }
    AppendMenuW(m, MF_STRING | (g_set.autoArrange ? MF_CHECKED : 0), ID_AUTOARRANGE, T(L"이미지 추가 시 자동 정렬"));
    AppendMenuW(m, MF_STRING | (g_set.replaceOnOpen ? MF_CHECKED : 0), ID_REPLACE, T(L"새로 열면 기존 이미지 닫기"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);

    HMENU s = CreatePopupMenu();
    AppendMenuW(s, MF_STRING, ID_SESS_SAVE, T(L"현재 상태 저장…\tCtrl+S"));
    AppendMenuW(s, MF_STRING, ID_SESS_LOAD, T(L"불러오기…\tCtrl+L"));
    AppendMenuW(s, MF_STRING | (FileExists(LastSessionPath()) ? 0 : MF_GRAYED), ID_SESS_LAST, T(L"마지막 세션 복원"));
    AppendRecentMenu(s);
    AppendMenuW(s, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(s, MF_STRING, ID_SESS_FOLDER, T(L"세션 폴더 열기"));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)s, T(L"세션 (보기 상태 저장)"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);

    AppendMenuW(m, MF_STRING, ID_RENAME, g_items.size() > 1 ? T(L"이름 바꾸기 (여러 장 한 번에)…\tF2") : T(L"이름 바꾸기…\tF2"));
    AppendMenuW(m, MF_STRING, ID_COPY, T(L"이미지 복사\tCtrl+C"));
    AppendMenuW(m, MF_STRING, ID_OPENLOC, T(L"파일 위치 열기"));
    AppendMenuW(m, MF_STRING, ID_DEFAULTAPP, T(L"기본 이미지 뷰어로 설정…"));
    AppendShortcutMenu(m);
    AppendMenuW(m, MF_STRING, ID_HELP, T(L"도움말\tF1"));
    AppendMenuW(m, MF_STRING | (FileExists(ManualPath()) ? 0 : MF_GRAYED), ID_MANUAL, T(L"사용설명서 (PDF)"));
    AppendUpdateMenu(m);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, ID_CLOSE, T(L"닫기\tEsc"));
    AppendMenuW(m, MF_STRING | (g_items.size() > 1 ? 0 : MF_GRAYED), ID_CLOSE_ALL, T(L"모두 닫기\tCtrl+Shift+W"));
    AppendMenuW(m, MF_STRING, ID_EXIT, T(L"Smart Viewer 종료"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, ID_CREDIT, L"Made by  하늘이고싶다  ·  joycg@naver.com");
    return m;
}

static HMENU BuildTrayMenu() {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, ID_LANG_KO, L"한국어");
    AppendMenuW(m, MF_STRING, ID_LANG_EN, L"English");
    CheckMenuRadioItem(m, ID_LANG_KO, ID_LANG_EN, g_lang == 1 ? ID_LANG_EN : ID_LANG_KO, MF_BYCOMMAND);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, ID_ADD, T(L"이미지 열기…"));
    AppendMenuW(m, MF_STRING, ID_PASTE, T(L"클립보드 이미지 붙여넣기\tCtrl+Shift+Alt+V"));
    AppendMenuW(m, MF_STRING, ID_SESS_LOAD, T(L"세션 불러오기…"));
    AppendMenuW(m, MF_STRING | (FileExists(LastSessionPath()) ? 0 : MF_GRAYED), ID_SESS_LAST, T(L"마지막 세션 복원"));
    AppendRecentMenu(m);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (g_items.empty() ? MF_GRAYED : 0), ID_FRONT, T(L"모든 이미지 앞으로"));
    AppendMenuW(m, MF_STRING | (g_items.empty() ? MF_GRAYED : 0), ID_ARRANGE, T(L"자동 정렬"));
    {
        HMENU ar = CreatePopupMenu();
        AppendMenuW(ar, MF_STRING, ID_AR_VERT, T(L"수직 정렬\tCtrl+Shift+V"));
        AppendMenuW(ar, MF_STRING, ID_AR_HORZ, T(L"수평 정렬\tCtrl+Shift+H"));
        AppendMenuW(ar, MF_STRING, ID_AR_GRID, T(L"그리드 정렬\tCtrl+Shift+G"));
        AppendMenuW(ar, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(ar, MF_STRING, ID_AR_TIDY, T(L"지금 배치대로 정렬\tCtrl+Shift+Alt+X"));
        AppendMenuW(m, MF_POPUP | (g_items.size() > 1 ? 0 : MF_GRAYED), (UINT_PTR)ar, T(L"정렬 (현재 크기 유지)"));
    }
    AppendMenuW(m, MF_STRING | (g_items.empty() ? MF_GRAYED : 0), ID_SESS_SAVE, T(L"세션 저장…"));
    AppendMenuW(m, MF_STRING | (g_set.topmost ? MF_CHECKED : 0), ID_TOPMOST, T(L"항상 위에 표시"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, ID_DEFAULTAPP, T(L"기본 이미지 뷰어로 설정…"));
    AppendMenuW(m, MF_STRING, ID_HELP, T(L"도움말"));
    AppendMenuW(m, MF_STRING | (FileExists(ManualPath()) ? 0 : MF_GRAYED), ID_MANUAL, T(L"사용설명서 (PDF)"));
    AppendUpdateMenu(m);
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (g_items.empty() ? MF_GRAYED : 0), ID_CLOSE_ALL, T(L"모두 닫기"));
    AppendMenuW(m, MF_STRING, ID_EXIT, T(L"종료"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, ID_CREDIT, L"Made by  하늘이고싶다  ·  joycg@naver.com");
    return m;
}

static void BringAllFront() {
    Item* last = nullptr;
    const UINT f = SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | SWP_NOACTIVATE;
    for (auto* it : g_items) {
        if (IsIconic(it->hwnd)) ShowWindow(it->hwnd, SW_SHOWNOACTIVATE);
        // Raising a normal window above another app's windows is unreliable with HWND_TOP alone;
        // a brief TOPMOST → NOTOPMOST round trip puts it at the top of the normal band.
        SetWindowPos(it->hwnd, HWND_TOPMOST, 0, 0, 0, 0, f);
        if (!g_set.topmost) SetWindowPos(it->hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, f);
        last = it;
    }
    if (last) SetForegroundWindow(last->hwnd);
}

static void ExitApp() {
    SaveLastSession();
    CloseAllNoSave();
    PostMessageW(g_host, WM_APP_CHECKEXIT, 1, 0);
}

static bool GlobalCommand(UINT id, HWND owner);

// ---------------------------------------------------------------- taskbar button / jump list / global hotkey
// While images are open, one Smart Viewer button sits on the taskbar (an invisible, click-through
// proxy window). Clicking it brings every image to the front; its right-click menu (jump list) and
// hover-preview buttons offer "always on top", arrange, open and close-all. Ctrl+Alt+Space works anywhere.
static const wchar_t* kProxyClass = L"SmartViewerTaskbarWnd";
static HWND g_proxy = nullptr;
static ITaskbarList3* g_tbl = nullptr;
static UINT g_msgTaskbarButtonCreated = 0;
static bool g_thumbButtonsAdded = false;
static bool g_hotkeyOk = false;
static HICON g_glyph[4] = {};  // front, pin off, pin on, grid
enum { HOTKEY_FRONT = 1 };

static HICON MakeGlyphIcon(int kind) {
    const int S = std::max(16, GetSystemMetrics(SM_CXSMICON));
    const float k = S / 16.f;
    std::vector<uint32_t> px((size_t)S * S, 0);
    uint32_t* d = px.data();
    if (kind == 0) {         // two stacked cards, the front one bright
        FillRoundRect(d, S, S, 1 * k, 5 * k, 10 * k, 14 * k, 1.5f * k, 0xFFFFFF, 0.45f);
        FillRoundRect(d, S, S, 5 * k, 1 * k, 15 * k, 11 * k, 1.5f * k, 0xFFFFFF, 1.f);
    } else if (kind == 1 || kind == 2) {  // pin: grey = off, blue = on
        uint32_t c = kind == 2 ? 0x6F86FF : 0xC8C8C8;
        FillRoundRect(d, S, S, 4.5f * k, 1 * k, 11.5f * k, 8 * k, 3.5f * k, c, 1.f);
        FillTriangle(d, S, S, 3 * k, 8.5f * k, 13 * k, 8.5f * k, 8 * k, 11.5f * k, c, 1.f);
        DrawLine(d, S, S, 8 * k, 11 * k, 8 * k, 15.5f * k, 1.6f * k, c, 1.f);
    } else {                 // 2x2 grid
        FillRoundRect(d, S, S, 1 * k, 1 * k, 7 * k, 7 * k, 1 * k, 0xFFFFFF, 1.f);
        FillRoundRect(d, S, S, 9 * k, 1 * k, 15 * k, 7 * k, 1 * k, 0xFFFFFF, 1.f);
        FillRoundRect(d, S, S, 1 * k, 9 * k, 7 * k, 15 * k, 1 * k, 0xFFFFFF, 1.f);
        FillRoundRect(d, S, S, 9 * k, 9 * k, 15 * k, 15 * k, 1 * k, 0xFFFFFF, 1.f);
    }
    BITMAPV5HEADER bi = {};
    bi.bV5Size = sizeof(bi);
    bi.bV5Width = S;
    bi.bV5Height = -S;
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000; bi.bV5GreenMask = 0x0000FF00; bi.bV5BlueMask = 0x000000FF; bi.bV5AlphaMask = 0xFF000000;
    void* bits = nullptr;
    HDC dc = GetDC(nullptr);
    HBITMAP color = CreateDIBSection(dc, (BITMAPINFO*)&bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, dc);
    if (!color) return nullptr;
    uint32_t* o = (uint32_t*)bits;
    for (int i = 0; i < S * S; ++i) {  // icons want straight alpha
        uint32_t c = px[i], a = c >> 24;
        if (!a) { o[i] = 0; continue; }
        uint32_t r = std::min(255u, ((c >> 16) & 0xFF) * 255 / a), g = std::min(255u, ((c >> 8) & 0xFF) * 255 / a),
                 b = std::min(255u, (c & 0xFF) * 255 / a);
        o[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }
    HBITMAP mask = CreateBitmap(S, S, 1, 1, nullptr);
    ICONINFO ii = {TRUE, 0, 0, mask, color};
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(mask);
    DeleteObject(color);
    return icon;
}

static void FillThumbButtons(THUMBBUTTON* b) {
    if (!g_glyph[0]) for (int i = 0; i < 4; ++i) g_glyph[i] = MakeGlyphIcon(i);
    const wchar_t* tips[3] = {T(L"모든 이미지 앞으로 (Ctrl+Alt+Space)"),
                              g_set.topmost ? T(L"항상 위에 표시: 켜짐 — 클릭하면 끔") : T(L"항상 위에 표시: 꺼짐 — 클릭하면 켬"),
                              T(L"자동 정렬")};
    UINT ids[3] = {ID_FRONT, ID_TOPMOST, ID_ARRANGE};
    HICON icons[3] = {g_glyph[0], g_set.topmost ? g_glyph[2] : g_glyph[1], g_glyph[3]};
    for (int i = 0; i < 3; ++i) {
        b[i] = THUMBBUTTON{};
        b[i].dwMask = (THUMBBUTTONMASK)(THB_ICON | THB_TOOLTIP | THB_FLAGS);
        b[i].iId = ids[i];
        b[i].hIcon = icons[i];
        b[i].dwFlags = THBF_ENABLED;
        wcsncpy(b[i].szTip, tips[i], 259);
    }
}
static void UpdateThumbButtons() {
    if (!g_tbl || !g_proxy || !g_thumbButtonsAdded) return;
    THUMBBUTTON b[3];
    FillThumbButtons(b);
    g_tbl->ThumbBarUpdateButtons(g_proxy, 3, b);
}

// Preview shown when hovering the taskbar button: the current board, scaled down.
static HBITMAP MakeBoardThumbnail(int maxW, int maxH) {
    long l = LONG_MAX, t = LONG_MAX, r = LONG_MIN, b = LONG_MIN;
    for (auto* it : g_items) {
        if (!it->bits) continue;
        l = std::min(l, (long)it->x); t = std::min(t, (long)it->y);
        r = std::max(r, (long)it->x + it->w); b = std::max(b, (long)it->y + it->h);
    }
    if (l >= r || t >= b || maxW <= 0 || maxH <= 0) return nullptr;
    double k = std::min(1.0, std::min((double)maxW / (r - l), (double)maxH / (b - t)));
    int W = std::max(1, (int)((r - l) * k)), H = std::max(1, (int)((b - t) * k));
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP hb = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hb) return nullptr;
    uint32_t* d = (uint32_t*)bits;
    memset(d, 0, (size_t)W * H * 4);
    GdiFlush();
    for (auto* it : g_items) {  // back to front
        if (!it->bits) continue;
        int dx = (int)((it->x - l) * k), dy = (int)((it->y - t) * k);
        int dw = std::max(1, (int)(it->w * k)), dh = std::max(1, (int)(it->h * k));
        Pixels src, sm;
        src.w = it->w; src.h = it->h;
        src.px.assign(it->bits, it->bits + (size_t)it->w * it->h);
        if (!ScalePixels(src, dw, dh, sm, 3)) continue;
        for (int y = 0; y < dh; ++y) {
            int yy = dy + y;
            if (yy < 0 || yy >= H) continue;
            for (int x = 0; x < dw; ++x) {
                int xx = dx + x;
                if (xx < 0 || xx >= W) continue;
                uint32_t s0 = sm.px[(size_t)y * dw + x], a = s0 >> 24;
                uint32_t& o = d[(size_t)yy * W + xx];
                if (a == 255) { o = s0; continue; }
                uint32_t inv = 255 - a;
                uint32_t oa = a + ((o >> 24) * inv) / 255, orr = ((s0 >> 16) & 0xFF) + (((o >> 16) & 0xFF) * inv) / 255;
                uint32_t og = ((s0 >> 8) & 0xFF) + (((o >> 8) & 0xFF) * inv) / 255, ob = (s0 & 0xFF) + ((o & 0xFF) * inv) / 255;
                o = (std::min(oa, 255u) << 24) | (std::min(orr, 255u) << 16) | (std::min(og, 255u) << 8) | std::min(ob, 255u);
            }
        }
    }
    return hb;
}

static LRESULT CALLBACK ProxyProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_msgTaskbarButtonCreated && msg == g_msgTaskbarButtonCreated) {
        if (!g_tbl && SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_tbl)))) {
            if (FAILED(g_tbl->HrInit())) { g_tbl->Release(); g_tbl = nullptr; }
        }
        if (g_tbl && !g_thumbButtonsAdded) {
            THUMBBUTTON b[3];
            FillThumbButtons(b);
            g_thumbButtonsAdded = SUCCEEDED(g_tbl->ThumbBarAddButtons(hwnd, 3, b));
        }
        return 0;
    }
    switch (msg) {
        case WM_ACTIVATE:
            if (LOWORD(wp) != WA_INACTIVE) PostMessageW(hwnd, WM_APP_FRONT, 0, 0);  // taskbar click
            break;
        case WM_SETFOCUS:
            PostMessageW(hwnd, WM_APP_FRONT, 0, 0);
            return 0;
        case WM_APP_FRONT:
            BringAllFront();
            return 0;
        case WM_SYSCOMMAND:
            // Clicking the taskbar button of the active window asks it to minimise; we bring the
            // images forward instead, and never let the invisible proxy minimise or maximise.
            switch (wp & 0xFFF0) {
                case SC_MINIMIZE: case SC_RESTORE: case SC_MAXIMIZE:
                    PostMessageW(hwnd, WM_APP_FRONT, 0, 0);
                    return 0;
            }
            break;
        case WM_COMMAND:
            if (HIWORD(wp) == THBN_CLICKED) {
                UINT id = LOWORD(wp);
                if (id == ID_ARRANGE) BringAllFront();
                GlobalCommand(id, hwnd);
                return 0;
            }
            break;
        case WM_DWMSENDICONICTHUMBNAIL: {
            HBITMAP hb = MakeBoardThumbnail(HIWORD(lp), LOWORD(lp));
            if (hb) { DwmSetIconicThumbnail(hwnd, hb, 0); DeleteObject(hb); }
            return 0;
        }
        case WM_DWMSENDICONICLIVEPREVIEWBITMAP:
            return 0;
        case WM_CLOSE:  // "Close window" in the taskbar menu
            CloseAll();
            return 0;
        case WM_DESTROY:
            g_thumbButtonsAdded = false;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void UpdateTaskbarButton() {
    if (g_items.empty()) {
        if (g_proxy) { HWND h = g_proxy; g_proxy = nullptr; DestroyWindow(h); }
        return;
    }
    wchar_t title[96];
    swprintf(title, 96, T(L"Smart Viewer — 이미지 %d개"), (int)g_items.size());
    if (!g_proxy) {
        g_proxy = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_LAYERED | WS_EX_TRANSPARENT, kProxyClass, title,
                                  WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX, 0, 0, 1, 1, nullptr, nullptr, g_inst, nullptr);
        if (!g_proxy) return;
        SetLayeredWindowAttributes(g_proxy, 0, 0, LWA_ALPHA);  // invisible and click-through
        BOOL on = TRUE;
        DwmSetWindowAttribute(g_proxy, DWMWA_FORCE_ICONIC_REPRESENTATION, &on, sizeof(on));
        DwmSetWindowAttribute(g_proxy, DWMWA_HAS_ICONIC_BITMAP, &on, sizeof(on));
        DwmSetWindowAttribute(g_proxy, DWMWA_DISALLOW_PEEK, &on, sizeof(on));
        ShowWindow(g_proxy, SW_SHOWNOACTIVATE);
    } else {
        SetWindowTextW(g_proxy, title);
    }
    DwmInvalidateIconicBitmaps(g_proxy);
    UpdateThumbButtons();
}

// Right-click menu of the taskbar button: each task re-launches the exe with a command switch,
// which the running copy receives through WM_COPYDATA.
static IShellLinkW* MakeTaskLink(const wchar_t* exe, const wchar_t* args, const wchar_t* title) {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link)))) return nullptr;
    link->SetPath(exe);
    link->SetArguments(args);
    link->SetIconLocation(exe, 0);
    link->SetDescription(title);
    IPropertyStore* ps = nullptr;
    if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&ps)))) {
        static const PROPERTYKEY kTitle = {{0xF29F85E0, 0x4FF9, 0x1068, {0xAB, 0x91, 0x08, 0x00, 0x2B, 0x27, 0xB3, 0xD9}}, 2};
        PROPVARIANT pv;
        PropVariantInit(&pv);
        size_t n = (wcslen(title) + 1) * sizeof(wchar_t);
        pv.vt = VT_LPWSTR;
        pv.pwszVal = (LPWSTR)CoTaskMemAlloc(n);
        if (pv.pwszVal) {
            memcpy(pv.pwszVal, title, n);
            ps->SetValue(kTitle, pv);
            ps->Commit();
        }
        PropVariantClear(&pv);
        ps->Release();
    }
    return link;
}

static void BuildJumpList() {
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    ICustomDestinationList* cdl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_DestinationList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&cdl)))) return;
    UINT slots = 0;
    IObjectArray* removed = nullptr;
    IObjectCollection* col = nullptr;
    if (SUCCEEDED(cdl->BeginList(&slots, IID_PPV_ARGS(&removed))) &&
        SUCCEEDED(CoCreateInstance(CLSID_EnumerableObjectCollection, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&col)))) {
        struct { const wchar_t* arg; const wchar_t* title; } tasks[] = {
            {L"/front", T(L"모든 이미지 앞으로  (Ctrl+Alt+Space)")},
            {L"/topmost", g_set.topmost ? T(L"항상 위에 표시 끄기  (지금 켜짐)") : T(L"항상 위에 표시 켜기")},
            {L"/arrange", T(L"자동 정렬")},
            {L"/open", T(L"이미지 열기…")},
            {L"/paste", T(L"클립보드 이미지 붙여넣기  (Ctrl+Shift+Alt+V)")},
            {L"/closeall", T(L"모두 닫기")},
        };
        for (auto& tk : tasks) {
            IShellLinkW* l = MakeTaskLink(exe, tk.arg, tk.title);
            if (l) { col->AddObject(l); l->Release(); }
        }
        IObjectArray* arr = nullptr;
        if (SUCCEEDED(col->QueryInterface(IID_PPV_ARGS(&arr)))) {
            cdl->AddUserTasks(arr);
            arr->Release();
        }
        cdl->CommitList();
    }
    if (col) col->Release();
    if (removed) removed->Release();
    cdl->Release();
}

static void RunShellCommand(const std::wstring& cmd) {
    if (cmd == L"front") BringAllFront();
    else if (cmd == L"topmost") GlobalCommand(ID_TOPMOST, g_host);
    else if (cmd == L"arrange") { BringAllFront(); GlobalCommand(ID_ARRANGE, g_host); }
    else if (cmd == L"open") PostMessageW(g_host, WM_APP_OPENDIALOG, 0, 0);
    else if (cmd == L"closeall") CloseAll();
    else if (cmd == L"paste") PasteClipboard(CursorPt());
}

// Commands that don't need an item. Returns true if handled.
static bool GlobalCommand(UINT id, HWND owner) {
    if (id >= ID_RECENT_BASE && id < ID_RECENT_BASE + 10) {
        size_t k = id - ID_RECENT_BASE;
        if (k < g_set.recent.size()) LoadSession(g_set.recent[k]);
        return true;
    }
    switch (id) {
        case ID_ADD: AddViaDialog(owner); return true;
        case ID_PASTE: PasteClipboard(CursorPt()); return true;
        case ID_ARRANGE: ArrangeAll(g_items.empty() ? CursorPt() : CenterOf(g_items.back())); return true;
        case ID_AUTOARRANGE: g_set.autoArrange = !g_set.autoArrange; SaveSettings(); return true;
        case ID_REPLACE: g_set.replaceOnOpen = !g_set.replaceOnOpen; SaveSettings(); return true;
        case ID_TOPMOST: {
            g_set.topmost = !g_set.topmost;
            ApplyTopmost();
            BringAllFront();  // either way the images come to the front right now
            SaveSettings();
            UpdateThumbButtons();
            BuildJumpList();  // the taskbar menu shows "켜기" or "끄기" to match
            const wchar_t* msg = g_set.topmost ? T(L"항상 위에 표시: 켜짐") : T(L"항상 위에 표시: 꺼짐");
            for (auto* o : g_items) ShowToast(o, msg);
            return true;
        }
        case ID_FRONT: BringAllFront(); return true;
        case ID_SESS_SAVE: SaveSessionDialog(owner); return true;
        case ID_SESS_LOAD: LoadSessionDialog(owner); return true;
        case ID_SESS_LAST: LoadSession(LastSessionPath()); return true;
        case ID_SESS_FOLDER:
            CreateDirectoryW(SessionsDir().c_str(), nullptr);
            ShellExecuteW(nullptr, L"open", SessionsDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return true;
        case ID_DEFAULTAPP: OpenDefaultAppsSettings(); return true;
        case ID_HELP: ShowHelp(owner); return true;
        case ID_MANUAL: OpenManual(); return true;
        case ID_AR_VERT: ArrangeKeepSize(AR_VERT); return true;
        case ID_AR_HORZ: ArrangeKeepSize(AR_HORZ); return true;
        case ID_AR_GRID: ArrangeKeepSize(AR_GRID); return true;
        case ID_AR_TIDY: ArrangeTidy(); return true;
        case ID_UPD_CHECK: UpdCheckAsync(g_host, WM_APP_UPDATE, true); return true;
        case ID_UPD_AUTO: g_set.updateCheck = !g_set.updateCheck; SaveSettings(); return true;
        case ID_UPD_INSTALL: UpdInstall(); return true;
        case ID_LANG_KO: case ID_LANG_EN:
            g_lang = (id == ID_LANG_EN) ? 1 : 0;
            SaveSettings();
            UpdateTrayTip();
            UpdateThumbButtons();
            BuildJumpList();
            for (auto* o : g_items) Render(o, true);
            Notify(APP_NAME, g_lang == 1 ? L"Language: English" : L"언어: 한국어");
            return true;
        case ID_CREDIT:
            ShellExecuteW(nullptr, L"open", L"mailto:joycg@naver.com?subject=Smart%20Viewer", nullptr, nullptr, SW_SHOWNORMAL);
            return true;
        case ID_CLOSE_ALL: CloseAll(); return true;
        case ID_EXIT: ExitApp(); return true;
    }
    return false;
}

static void ItemCommand(Item* it, UINT id) {
    POINT c = CenterOf(it);
    switch (id) {
        case ID_Z25: ZoomAt(it, 0.25, c, true); return;
        case ID_Z50: ZoomAt(it, 0.5, c, true); return;
        case ID_Z75: ZoomAt(it, 0.75, c, true); return;
        case ID_Z100: ZoomAt(it, 1.0, c, true); return;
        case ID_Z150: ZoomAt(it, 1.5, c, true); return;
        case ID_Z200: ZoomAt(it, 2.0, c, true); return;
        case ID_Z300: ZoomAt(it, 3.0, c, true); return;
        case ID_ZFIT: FitToScreen(it); return;
        case ID_ZIN: ZoomAt(it, it->scale * 1.25, c, true); return;
        case ID_ZOUT: ZoomAt(it, it->scale / 1.25, c, true); return;
        case ID_ROT_R: Rotate(it, 1); return;
        case ID_ROT_L: Rotate(it, 3); return;
        case ID_ROT_180: Rotate(it, 2); return;
        case ID_FLIP_H: Flip(it, true); return;
        case ID_FLIP_V: Flip(it, false); return;
        case ID_ROT_RESET: ResetTransform(it); return;
        case ID_CONV_PNG: case ID_CONV_JPG: case ID_CONV_BMP: case ID_CONV_TIFF: case ID_CONV_GIF: case ID_CONV_ICO:
            ExportImage(it, FmtFromId(id), TW(it), TH(it), g_set.jpegQuality); return;
        case ID_CONV_CUSTOM: ExportCustom(it); return;
        case ID_COMPRESS: CompressImage(it); return;
        case ID_PRINT: PrintItems(it); return;
        case ID_FULL: ToggleFull(it); return;
        case ID_PG_PREV: if (it->vec) GoToPage(it, VecPage(it->vec) - 1); return;
        case ID_PG_NEXT: if (it->vec) GoToPage(it, VecPage(it->vec) + 1); return;
        case ID_VEC_BG:
            if (it->vec) {
                it->vecTransparent = !it->vecTransparent;
                InvalidateXf(it);
                Render(it, true);
                ShowToast(it, it->vecTransparent ? T(L"배경: 투명") : VecIsModel(it->vec) ? T(L"배경: 스튜디오") : T(L"배경: 흰색"));
            }
            return;
        case ID_M_RESET: case ID_M_FRONT: case ID_M_SIDE: case ID_M_TOP:
            if (it->vec && VecIsModel(it->vec)) {
                if (id == ID_M_RESET) VecResetView(it->vec);
                else VecOrbit(it->vec, id == ID_M_SIDE ? 90.f : 0.f, id == ID_M_TOP ? 89.f : 0.f);
                InvalidateXf(it);
                Render(it, true);
            }
            return;
        case ID_M_WIRE:
            if (it->vec && VecIsModel(it->vec)) {
                VecSetWire(it->vec, !VecWire(it->vec));
                InvalidateXf(it);
                Render(it, true);
                ShowToast(it, VecWire(it->vec) ? T(L"와이어프레임: 켜짐") : T(L"와이어프레임: 꺼짐"));
            }
            return;
        case ID_M_OPENMAX: {
            std::wstring status;
            if (OpenIn3dsMax(it->hwnd, it->path, status)) ShowToast(it, status);
            return;
        }
        case ID_V_PLAY: TogglePlay(it); return;
        case ID_V_BACK: SeekBy(it, -5.0); return;
        case ID_V_FWD: SeekBy(it, 5.0); return;
        case ID_V_STEPB: StepFrame(it, -1); return;
        case ID_V_STEPF: StepFrame(it, 1); return;
        case ID_V_LOOP: if (it->video) { VideoSetLoop(it->video, !VideoLoop(it->video)); ShowToast(it, VideoLoop(it->video) ? T(L"반복 재생 켬") : T(L"반복 재생 끔")); } return;
        case ID_V_MUTE: ToggleMute(it); return;
        case ID_SUB_ON: case ID_SUB_OFF:
            if (it->subs) {
                it->subsOn = id == ID_SUB_ON;
                ShowToast(it, it->subsOn ? T(L"자막 보기") : T(L"자막 끄기"));
            }
            return;
        case ID_SUB_LOAD: {
            std::vector<wchar_t> buf(4096, 0);
            std::wstring filter = MakeFilter({{T(L"자막 (*.smi, *.srt, *.vtt, *.ass)"), L"*.smi;*.sami;*.srt;*.vtt;*.ass;*.ssa"},
                                              {T(L"모든 파일"), L"*.*"}});
            std::wstring dir = DirOf(it->path);
            OPENFILENAMEW ofn = {sizeof(ofn)};
            ofn.hwndOwner = it->hwnd;
            ofn.lpstrFilter = filter.c_str();
            ofn.lpstrFile = buf.data();
            ofn.nMaxFile = (DWORD)buf.size();
            ofn.lpstrInitialDir = dir.c_str();
            ofn.lpstrTitle = T(L"자막 불러오기");
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
            g_modal++;
            BOOL ok = GetOpenFileNameW(&ofn);
            g_modal--;
            if (ok) LoadSubtitles(it, buf.data());
            return;
        }
        case ID_SUB_EARLY: case ID_SUB_LATE: case ID_SUB_RESET:
            if (it->subs) {
                // "faster" = the subtitles appear earlier
                SubShift(it->subs, id == ID_SUB_RESET ? 0.0 : id == ID_SUB_EARLY ? -0.5 : 0.5);
                wchar_t b[64];
                swprintf(b, 64, T(L"자막 싱크 %+.1f초"), SubOffset(it->subs));
                ShowToast(it, b);
            }
            return;
        case ID_V_VOL100: case ID_V_VOL75: case ID_V_VOL50: case ID_V_VOL25:
            if (it->video) {
                double target = id == ID_V_VOL100 ? 1.0 : id == ID_V_VOL75 ? 0.75 : id == ID_V_VOL50 ? 0.5 : 0.25;
                ChangeVolume(it, target - VideoVolume(it->video));
            }
            return;
        case ID_GZIN: GroupZoom(1.25); return;
        case ID_GZOUT: GroupZoom(1 / 1.25); return;
        case ID_KEYS_INFO: return;
        case ID_PREV: NavigateFolder(it, -1); return;
        case ID_NEXT: NavigateFolder(it, 1); return;
        case ID_OP100: it->opacity = 255; Present(it); return;
        case ID_OP90: it->opacity = 230; Present(it); return;
        case ID_OP75: it->opacity = 191; Present(it); return;
        case ID_OP50: it->opacity = 128; Present(it); return;
        case ID_OP30: it->opacity = 77; Present(it); return;
        case ID_COPY: CopyToClipboard(it); return;
        case ID_RENAME: RenameItems(it); return;
        case ID_OPENLOC: OpenFileLocation(it); return;
        case ID_CLOSE: CloseItem(it); return;
    }
    if (id >= ID_V_RATE_BASE && id < ID_V_RATE_BASE + 7) { SetRate(it, kRates[id - ID_V_RATE_BASE]); return; }
    GlobalCommand(id, it->hwnd);
}

// ---------------------------------------------------------------- item window
static void UpdateHover(Item* it, int mx, int my) {
    bool changed = false;
    if (!it->hover) {
        it->hover = true;
        changed = true;
        if (it->folderCount == 0) UpdateFolderPos(it);
        TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, it->hwnd, 0};
        TrackMouseEvent(&tme);
    }
    float cx, cy, r;
    CloseButtonGeom(it, cx, cy, r);
    bool onClose = ShowOverlay(it) && ((mx - cx) * (mx - cx) + (my - cy) * (my - cy) <= r * r * 1.2f);
    if (onClose != it->hoverClose) { it->hoverClose = onClose; changed = true; }
    bool onOpen = InOpenButton(it, mx, my);
    if (onOpen != it->hoverOpen) { it->hoverOpen = onOpen; changed = true; }
    if (onOpen) SetCursor(LoadCursorW(nullptr, IDC_HAND));
    if (changed) Render(it, it->scaledHQ || IsNative(it));
}

static LRESULT CALLBACK ItemProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Item* it = (Item*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_NCCREATE: {
            auto cs = (CREATESTRUCTW*)lp;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
            ((Item*)cs->lpCreateParams)->hwnd = hwnd;
            DragAcceptFiles(hwnd, TRUE);
            ApplyDarkMode(hwnd);
            break;
        }
        case WM_MOUSEACTIVATE:
            return MA_ACTIVATE;
        case WM_LBUTTONDOWN: {
            if (!it) break;
            SetFocus(hwnd);
            int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
            float cx, cy, r;
            CloseButtonGeom(it, cx, cy, r);
            it->downOnClose = ShowOverlay(it) && ((mx - cx) * (mx - cx) + (my - cy) * (my - cy) <= r * r * 1.2f);
            it->downOnControl = false;
            it->downOnOpen = !it->downOnClose && InOpenButton(it, mx, my);
            if (it->downOnOpen) { SetCapture(hwnd); return 0; }
            if (!it->downOnClose && it->vec && VecIsModel(it->vec) && !(GetKeyState(VK_CONTROL) & 0x8000) &&
                !(GetKeyState(VK_MENU) & 0x8000)) {
                it->orbiting = true;
                GetCursorPos(&it->orbitStart);
                VecViewAngles(it->vec, it->orbitYaw, it->orbitPitch);
                SetCapture(hwnd);
                return 0;
            }
            if (it->video && !it->downOnClose) {
                BarGeom g = GetBarGeom(it);
                if (g.show && my >= g.top && my <= g.top + g.h) {
                    it->downOnControl = true;
                    float dx = mx - g.playCx, dy = my - g.playCy;
                    if (dx * dx + dy * dy <= g.playR * g.playR * 1.6f) {
                        TogglePlay(it);
                    } else if (mx >= g.trackX0 - 8 && mx <= g.trackX1 + 8) {
                        it->scrubbing = true;
                        SetCapture(hwnd);
                        SeekToBar(it, mx);
                    }
                    return 0;
                }
            }
            it->lDown = true;
            it->dragging = false;
            it->downPt = POINT{mx, my};
            SetCapture(hwnd);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!it) break;
            int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
            if (it->scrubbing) { SeekToBar(it, mx); return 0; }
            if (it->orbiting) {
                POINT p;
                GetCursorPos(&p);
                float k = 96.f / DpiOf(hwnd) * 0.45f;  // degrees per pixel
                VecOrbit(it->vec, it->orbitYaw - (p.x - it->orbitStart.x) * k, it->orbitPitch + (p.y - it->orbitStart.y) * k);
                InvalidateXf(it);
                Render(it, false);
                ScheduleHQ(it);
                SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                return 0;
            }
            if (g_mDrag && g_mWnd == hwnd) {
                POINT p;
                GetCursorPos(&p);
                int dx = p.x - g_mStart.x, dy = p.y - g_mStart.y;
                HDWP dwp = BeginDeferWindowPos((int)g_mOrig.size());
                for (auto& o : g_mOrig) {
                    Item* t = FindItem(o.hwnd);
                    if (!t) continue;
                    if (IsCropped(t) || t->full) { SetGeometry(t, o.ix + dx, o.iy + dy, t->scale, false); continue; }
                    if (dwp) dwp = DeferWindowPos(dwp, t->hwnd, nullptr, o.ix + dx, o.iy + dy, 0, 0,
                                                  SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                }
                if (dwp) EndDeferWindowPos(dwp);
                SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                return 0;
            }
            if (it->panning) {
                POINT p;
                GetCursorPos(&p);
                int oldIx = it->ix, oldIy = it->iy;
                SetGeometry(it, it->panIx + (p.x - it->panStart.x), it->panIy + (p.y - it->panStart.y), it->scale, false);
                if (g_groupDrag) {
                    int dx = it->ix - oldIx, dy = it->iy - oldIy;
                    for (auto* o : g_items) if (o != it) MoveBy(o, dx, dy);
                }
                return 0;
            }
            if (it->lDown && !it->downOnClose && !it->dragging) {
                if (std::abs(mx - it->downPt.x) > GetSystemMetrics(SM_CXDRAG) ||
                    std::abs(my - it->downPt.y) > GetSystemMetrics(SM_CYDRAG)) {
                    if (it->full && !IsCropped(it)) { it->lDown = false; ReleaseCapture(); return 0; }
                    if (IsCropped(it)) {
                        // zoomed beyond the screen: drag pans the image inside the viewport
                        it->panning = true;
                        it->lDown = false;
                        g_groupDrag = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                        POINT p = {it->downPt.x, it->downPt.y};
                        ClientToScreen(hwnd, &p);
                        it->panStart = p;
                        it->panIx = it->ix;
                        it->panIy = it->iy;
                        SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                        return 0;
                    }
                    it->dragging = true;
                    it->lDown = false;
                    g_groupDrag = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                    ReleaseCapture();
                    SendMessageW(hwnd, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, 0);  // native move loop
                    g_groupDrag = false;
                    it->dragging = false;
                    return 0;
                }
            }
            if (it->full) {
                bool wasHidden = GetTickCount() >= it->uiUntil;
                ShowFullUi(it);
                if (wasHidden) Render(it, it->scaledHQ);
                return 0;
            }
            UpdateHover(it, mx, my);
            return 0;
        }
        case WM_LBUTTONUP: {
            if (!it) break;
            if (it->orbiting) {
                it->orbiting = false;
                ReleaseCapture();
                Render(it, true);
                return 0;
            }
            if (it->downOnOpen) {
                it->downOnOpen = false;
                ReleaseCapture();
                if (InOpenButton(it, GET_X_LPARAM(lp), GET_Y_LPARAM(lp))) {
                    std::wstring status;
                    if (OpenIn3dsMax(hwnd, it->path, status)) ShowToast(it, status);
                }
                return 0;
            }
            if (it->scrubbing) {
                it->scrubbing = false;
                ReleaseCapture();
                Render(it, true);
                return 0;
            }
            if (it->panning) {
                it->panning = false;
                g_groupDrag = false;
                ReleaseCapture();
                Render(it, true);
                return 0;
            }
            ReleaseCapture();
            bool wasDown = it->lDown;
            it->lDown = false;
            if (wasDown && it->downOnClose) {
                int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
                float cx, cy, r;
                CloseButtonGeom(it, cx, cy, r);
                if ((mx - cx) * (mx - cx) + (my - cy) * (my - cy) <= r * r * 1.2f) { CloseItem(it); return 0; }
            }
            // single click on a video toggles play/pause (delayed so a double-click can zoom instead)
            if (wasDown && it->video && !it->downOnClose && !it->downOnControl)
                SetTimer(hwnd, TIMER_CLICK, GetDoubleClickTime(), nullptr);
            return 0;
        }
        case WM_LBUTTONDBLCLK: {
            if (!it) break;
            KillTimer(hwnd, TIMER_CLICK);
            if (it->downOnClose || it->downOnControl || InOpenButton(it, GET_X_LPARAM(lp), GET_Y_LPARAM(lp))) return 0;
            if (it->vec && VecIsModel(it->vec) && !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000)) {
                VecResetView(it->vec);  // 3D: double-click = back to the first view
                InvalidateXf(it);
                Render(it, true);
                ShowToast(it, T(L"처음 시점"));
                return 0;
            }
            POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ClientToScreen(hwnd, &p);
            if (it->full) {  // full screen: screen fit <-> 100% (original pixels)
                double fit = FullFitScale(it);
                if (std::fabs(it->scale - fit) < 0.004 && std::fabs(fit - 1.0) >= 0.004) ZoomAt(it, 1.0, p, true);
                else FitToScreen(it);
                return 0;
            }
            if (std::fabs(it->scale - 1.0) < 0.004) {
                RECT wa = WorkAreaOf(hwnd);
                double s = std::min((wa.right - wa.left) * 0.92 / TW(it), (wa.bottom - wa.top) * 0.92 / TH(it));
                if (s >= 1.0) s = 0.5;  // already fits: toggle to half
                ZoomAt(it, s, p, true);
            } else {
                ZoomAt(it, 1.0, p, true);
            }
            return 0;
        }
        case WM_MBUTTONDOWN: {
            if (!it) break;
            g_mOrig.clear();
            bool all = (wp & MK_SHIFT) && !it->full;  // Shift + wheel-button drag moves every image
            for (auto* o : g_items)
                if (o == it || (all && !o->full)) g_mOrig.push_back({o->hwnd, o->ix, o->iy});
            GetCursorPos(&g_mStart);
            g_mDrag = true;
            g_mWnd = hwnd;
            SetCapture(hwnd);
            SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
            return 0;
        }
        case WM_MBUTTONUP:
            if (g_mDrag) {
                g_mDrag = false;
                g_mWnd = nullptr;
                ReleaseCapture();
                return 0;
            }
            break;
        case WM_XBUTTONUP:
            if (it) {
                NavigateFolder(it, GET_XBUTTON_WPARAM(wp) == XBUTTON1 ? -1 : 1);
                return TRUE;
            }
            break;
        case WM_MOUSELEAVE:
            if (it && it->hover) {
                it->hover = false;
                it->hoverClose = false;
                it->hoverOpen = false;
                Render(it, it->scaledHQ || IsNative(it));
            }
            return 0;
        case WM_SETCURSOR:
            if (it && it->full && GetTickCount() >= it->uiUntil) { SetCursor(nullptr); return TRUE; }
            if (it && it->hoverOpen && LOWORD(lp) == HTCLIENT) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
            if (it && it->hoverClose) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
            if (it && IsCropped(it)) { SetCursor(LoadCursorW(nullptr, IDC_SIZEALL)); return TRUE; }
            break;
        case WM_CAPTURECHANGED:
            if (it && it->panning && (HWND)lp != hwnd) { it->panning = false; g_groupDrag = false; Render(it, true); }
            if (g_mDrag && g_mWnd == hwnd && (HWND)lp != hwnd) { g_mDrag = false; g_mWnd = nullptr; }
            if (it && it->orbiting && (HWND)lp != hwnd) { it->orbiting = false; Render(it, true); }
            break;
        case WM_SYSCOMMAND:
            if ((wp & 0xFFF0) == SC_KEYMENU) return 0;  // Alt (+wheel) must not beep or open a menu
            break;
        case WM_MOUSEWHEEL: {
            if (!it) break;
            POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            // route to the image under the cursor
            HWND under = WindowFromPoint(p);
            Item* target = FindItem(under);
            if (target && target != it) { it = target; }
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            double notches = delta / 120.0;
            WORD keys = GET_KEYSTATE_WPARAM(wp);
            bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
            if (alt || ((keys & MK_CONTROL) && (keys & MK_SHIFT))) {
                int op = (int)it->opacity + (int)std::lround(notches * 13);
                it->opacity = (BYTE)std::max(25, std::min(255, op));
                Present(it);
            } else if (keys & MK_CONTROL) {
                // browse the folder like ← / →: wheel up = previous, wheel down = next (one image per notch)
                static int acc = 0;
                acc += delta;
                if (acc >= WHEEL_DELTA || acc <= -WHEEL_DELTA) {
                    int dir = acc > 0 ? -1 : 1;
                    acc = 0;  // one image per notch, also for fast spins
                    NavigateFolder(it, dir);
                }
            } else if (keys & MK_SHIFT) {
                if (!it->full) GroupZoom(std::pow(1.12, notches));
            } else {
                ZoomAt(it, it->scale * std::pow(1.12, notches), p, false);
            }
            return 0;
        }
        case WM_APP_VIDEOEVT:
            if (it && it->video) {
                if (wp == 1009 /*first frame*/ || wp == 19 /*ended*/ || wp == 17 /*seeked*/) { VideoTick(it->video); Render(it, true); }
                else if (wp == 5 /*error*/) ShowToast(it, T(L"재생 오류: 이 영상의 코덱을 지원하지 않을 수 있습니다"));
            }
            return 0;
        case WM_ACTIVATE:
            if (it && LOWORD(wp) != WA_INACTIVE && it->video) SetAudioFocus(it);
            break;
        case WM_TIMER:
            if (it && wp == TIMER_VIDEO) {
                if (it->video && VideoTick(it->video)) Render(it, true);
                return 0;
            }
            if (it && wp == TIMER_CLICK) {
                KillTimer(hwnd, TIMER_CLICK);
                TogglePlay(it);
                return 0;
            }
            if (it && wp == TIMER_TOAST) {
                KillTimer(hwnd, TIMER_TOAST);
                Render(it, true);
                return 0;
            }
            if (it && wp == TIMER_UI) {
                KillTimer(hwnd, TIMER_UI);
                if (it->full) { Render(it, true); SetCursor(nullptr); }
                return 0;
            }
            if (it && wp == TIMER_HQ) {
                KillTimer(hwnd, TIMER_HQ);
                if (!it->scaledHQ && !it->panning && !it->orbiting && !IsNative(it)) Render(it, true);
                return 0;
            }
            break;
        case WM_CONTEXTMENU:
        case WM_RBUTTONUP: {
            if (!it) break;
            POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (msg == WM_RBUTTONUP) ClientToScreen(hwnd, &p);
            else if (lp == -1) p = CenterOf(it);
            HMENU m = BuildItemMenu(it);
            g_modal++;
            UINT cmd = (UINT)TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, hwnd, nullptr);
            g_modal--;
            DestroyMenu(m);
            if (cmd) {
                if (FindItem(hwnd)) ItemCommand(it, cmd);
            }
            return 0;
        }
        case WM_KEYDOWN: {
            if (!it) break;
            bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            POINT c = CenterOf(it);
            switch (wp) {
                case VK_ESCAPE:
                    if (it->full) ExitFull(it);
                    else CloseItem(it);
                    return 0;
                case VK_F11: ToggleFull(it); return 0;
                case 'W':
                    if (ctrl) { if (shift) CloseAll(); else CloseItem(it); }
                    else if (it->vec && VecIsModel(it->vec)) ItemCommand(it, ID_M_WIRE);
                    return 0;
                case 'O': if (ctrl) AddViaDialog(hwnd); return 0;
                case 'S':
                    if (ctrl) SaveSessionDialog(hwnd);
                    else if (it->video && it->subs) ItemCommand(it, it->subsOn ? ID_SUB_OFF : ID_SUB_ON);
                    else if (it->video) ShowToast(it, T(L"자막 없음 — 메뉴 → 자막 → 자막 불러오기"));
                    return 0;
                case 'E': if (ctrl) ExportCustom(it); return 0;
                case 'Q': if (ctrl) CompressImage(it); return 0;
                case 'P': if (ctrl) PrintItems(it); return 0;
                case 'C': if (ctrl) CopyToClipboard(it); return 0;
                case 'L':
                    if (ctrl) LoadSessionDialog(hwnd);
                    else Rotate(it, 3);
                    return 0;
                case 'R': Rotate(it, shift ? 3 : 1); return 0;
                case 'H':
                    if (ctrl && shift) ArrangeKeepSize(AR_HORZ);
                    else if (!ctrl) Flip(it, true);
                    return 0;
                case 'V':
                    if (ctrl && (!shift || (GetKeyState(VK_MENU) & 0x8000))) PasteClipboard(CursorPt());
                    else if (ctrl && shift) ArrangeKeepSize(AR_VERT);
                    else if (!ctrl) Flip(it, false);
                    return 0;
                case 'G': if (ctrl && shift) ArrangeKeepSize(AR_GRID); return 0;
                case 'X': if (ctrl && shift && (GetKeyState(VK_MENU) & 0x8000)) ArrangeTidy(); return 0;
                case 'B': if (!ctrl && it->vec) ItemCommand(it, ID_VEC_BG); return 0;
                case 'F':
                    if (shift) ToggleFull(it);
                    else FitToScreen(it);
                    return 0;
                case VK_RETURN: if (GetKeyState(VK_MENU) & 0x8000) ToggleFull(it); return 0;
                case 'A': if (!ctrl) ArrangeAll(c); return 0;
                case 'T': GlobalCommand(ID_TOPMOST, hwnd); return 0;
                case '1': case '0': case VK_NUMPAD1: case VK_NUMPAD0:
                    if (wp == '1' || wp == VK_NUMPAD1 || ctrl) ZoomAt(it, 1.0, c, true);
                    return 0;
                case VK_OEM_PLUS: case VK_ADD:
                    if (ctrl && !it->full) GroupZoom(1.25);
                    else ZoomAt(it, it->scale * 1.25, c, true);
                    return 0;
                case VK_OEM_MINUS: case VK_SUBTRACT:
                    if (ctrl && !it->full) GroupZoom(1 / 1.25);
                    else ZoomAt(it, it->scale / 1.25, c, true);
                    return 0;
                case VK_F1: ShowHelp(hwnd); return 0;
                case VK_F2: RenameItems(it); return 0;
                case VK_PRIOR: NavigateFolder(it, -1); return 0;
                case VK_NEXT: NavigateFolder(it, 1); return 0;
                case VK_HOME: NavigateFolder(it, 1, 1); return 0;
                case VK_END: NavigateFolder(it, -1, 2); return 0;
                case VK_SPACE:
                    if (it->video) TogglePlay(it);
                    return 0;
                case 'M': if (it->video) ToggleMute(it); return 0;
                case VK_OEM_COMMA: if (it->video) StepFrame(it, -1); return 0;
                case VK_OEM_PERIOD: if (it->video) StepFrame(it, 1); return 0;
                case VK_OEM_4: if (it->video) StepRate(it, -1); return 0;  // [
                case VK_OEM_6: if (it->video) StepRate(it, 1); return 0;   // ]
                case VK_LEFT: case VK_RIGHT:
                    if (!ctrl && shift && it->video) { SeekBy(it, wp == VK_RIGHT ? 5.0 : -5.0); return 0; }
                    if (!ctrl) { NavigateFolder(it, wp == VK_RIGHT ? 1 : -1); return 0; }
                    // fall through: Ctrl+arrow moves the image
                case VK_UP: case VK_DOWN: {
                    if (!ctrl && (wp == VK_UP || wp == VK_DOWN)) {
                        if (it->video) ChangeVolume(it, wp == VK_UP ? 0.1 : -0.1);
                        return 0;
                    }
                    int step = shift ? 10 : 1;
                    int dx = wp == VK_LEFT ? -step : wp == VK_RIGHT ? step : 0;
                    int dy = wp == VK_UP ? -step : wp == VK_DOWN ? step : 0;
                    MoveBy(it, dx, dy);
                    if (IsCropped(it)) ScheduleHQ(it);
                    return 0;
                }
            }
            break;
        }
        case WM_MOVING: {
            if (!it || !g_groupDrag) break;
            RECT* r = (RECT*)lp;
            int dx = r->left - it->x, dy = r->top - it->y;
            if (dx || dy) {
                HDWP dwp = BeginDeferWindowPos((int)g_items.size());
                for (auto* o : g_items) {
                    if (o == it) continue;
                    if (IsCropped(o)) { MoveBy(o, dx, dy); continue; }
                    o->x += dx; o->ix += dx;
                    o->y += dy; o->iy += dy;
                    if (dwp) dwp = DeferWindowPos(dwp, o->hwnd, nullptr, o->x, o->y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                }
                if (dwp) EndDeferWindowPos(dwp);
            }
            break;
        }
        case WM_WINDOWPOSCHANGED: {
            if (!it) break;
            auto wpz = (WINDOWPOS*)lp;
            if (!(wpz->flags & SWP_NOMOVE)) {
                it->x = wpz->x;
                it->y = wpz->y;
                if (!it->full && !it->cropX) it->ix = wpz->x;
                if (!it->full && !it->cropY) it->iy = wpz->y;
            }
            return 0;
        }
        case WM_DPICHANGED:
            return 0;  // keep pixel-exact size; we handle DPI ourselves
        case WM_DROPFILES: {
            HDROP hd = (HDROP)wp;
            UINT n = DragQueryFileW(hd, 0xFFFFFFFF, nullptr, 0);
            std::vector<std::wstring> files;
            for (UINT i = 0; i < n; ++i) {
                UINT len = DragQueryFileW(hd, i, nullptr, 0);
                std::wstring f(len, L'\0');
                DragQueryFileW(hd, i, &f[0], len + 1);
                files.push_back(f);
            }
            POINT p;
            DragQueryPoint(hd, &p);
            ClientToScreen(hwnd, &p);
            DragFinish(hd);
            if (it && it->video && files.size() == 1 && IsSubtitleExt(files[0])) { LoadSubtitles(it, files[0]); return 0; }
            OpenPaths(files, true, p);
            return 0;
        }
        case WM_CLOSE:
            if (it) { CloseItem(it); return 0; }
            break;
        case WM_DESTROY: {
            if (!it) break;
            KillTimer(hwnd, TIMER_HQ);
            KillTimer(hwnd, TIMER_CLICK);
            KillTimer(hwnd, TIMER_TOAST);
            SubFree(it->subs);
            it->subs = nullptr;
            g_subCache.erase(hwnd);
            g_items.erase(std::remove(g_items.begin(), g_items.end(), it), g_items.end());
            DetachVideo(it);
            if (it->vec) { VecClose(it->vec); it->vec = nullptr; }
            if (it->memDC && it->oldBmp) SelectObject(it->memDC, it->oldBmp);
            if (it->dib) DeleteObject(it->dib);
            if (it->memDC) DeleteDC(it->memDC);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            delete it;
            UpdateTrayTip();
            PostMessageW(g_host, WM_APP_CHECKEXIT, 0, 0);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------- host window (IPC + tray)
static void QueuePaths(const std::vector<std::wstring>& paths) {
    g_pending.insert(g_pending.end(), paths.begin(), paths.end());
    SetTimer(g_host, TIMER_BATCH, 280, nullptr);  // debounce: Explorer launches one process per file
}

static LRESULT CALLBACK HostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_msgTaskbarCreated && msg == g_msgTaskbarCreated && g_nid.hWnd) {
        Shell_NotifyIconW(NIM_ADD, &g_nid);  // Explorer restarted
        g_nid.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &g_nid);
        return 0;
    }
    switch (msg) {
        case WM_COPYDATA: {
            auto cds = (COPYDATASTRUCT*)lp;
            if (!cds || cds->dwData != kCopyDataTag || !cds->lpData) return FALSE;
            std::wstring payload((const wchar_t*)cds->lpData, cds->cbData / sizeof(wchar_t));
            payload.resize(wcsnlen(payload.c_str(), payload.size()));  // sender includes the terminating NUL
            std::vector<std::wstring> parts;
            size_t start = 0;
            while (start <= payload.size()) {
                size_t k = payload.find(L'\n', start);
                if (k == std::wstring::npos) k = payload.size();
                std::wstring s = payload.substr(start, k - start);
                if (!s.empty()) parts.push_back(s);
                start = k + 1;
            }
            if (!parts.empty() && parts[0].compare(0, 5, L"#CMD:") == 0) {
                RunShellCommand(parts[0].substr(5));
                return TRUE;
            }
            if (parts.empty() || parts[0] == L"#DIALOG") {
                if (g_items.empty()) PostMessageW(hwnd, WM_APP_OPENDIALOG, 0, 0);
                else BringAllFront();
            } else {
                QueuePaths(parts);
            }
            return TRUE;
        }
        case WM_TIMER:
            if (wp == TIMER_BATCH) {
                KillTimer(hwnd, TIMER_BATCH);
                std::vector<std::wstring> batch;
                batch.swap(g_pending);
                if (!batch.empty()) OpenPaths(batch, false, CursorPt());
                return 0;
            }
            break;
        case WM_HOTKEY:
            if (wp == HOTKEY_FRONT && !g_items.empty()) BringAllFront();
            return 0;
        case WM_APP_PREFETCHED:
            OnPrefetched((Prefetched*)lp);
            return 0;
        case WM_APP_UPDATE:
            OnUpdateChecked(wp == 1, (UpdInfo*)lp);
            return 0;
        case WM_APP_UPDATEDL:
            OnUpdateDownloaded((std::wstring*)lp);
            return 0;
        case WM_APP_PASTE:
            if (!PasteClipboard(CursorPt())) PostMessageW(hwnd, WM_APP_CHECKEXIT, 0, 0);
            return 0;
        case WM_APP_OPENDIALOG: {
            auto files = AskOpenFiles(nullptr);
            if (!files.empty()) OpenPaths(files, false, CursorPt());
            else PostMessageW(hwnd, WM_APP_CHECKEXIT, 0, 0);
            return 0;
        }
        case WM_APP_CHECKEXIT:
            if (wp == 1 || (g_items.empty() && g_pending.empty() && g_modal == 0)) {
                if (g_items.empty()) DestroyWindow(hwnd);
            }
            return 0;
        case WM_APP_TRAY: {
            UINT ev = LOWORD(lp);
            if (ev == NIN_SELECT || ev == NIN_KEYSELECT) {
                if (!g_items.empty()) BringAllFront();
                return 0;
            }
            if (ev == WM_CONTEXTMENU) {
                POINT p;
                GetCursorPos(&p);
                SetForegroundWindow(hwnd);
                HMENU m = BuildTrayMenu();
                g_modal++;
                UINT cmd = (UINT)TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, p.x, p.y, hwnd, nullptr);
                g_modal--;
                DestroyMenu(m);
                PostMessageW(hwnd, WM_NULL, 0, 0);
                if (cmd) GlobalCommand(cmd, hwnd);
                PostMessageW(hwnd, WM_APP_CHECKEXIT, 0, 0);
            }
            return 0;
        }
        case WM_CLOSE:  // e.g. the installer closing a running copy: keep the board as "last session"
            ExitApp();
            return 0;
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION:
            if (wp) SaveLastSession();  // Windows is signing out / shutting down
            return 0;
        case WM_DESTROY:
            if (g_nid.hWnd) Shell_NotifyIconW(NIM_DELETE, &g_nid);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------- entry
static bool ForwardToRunningInstance(const std::vector<std::wstring>& paths, const std::wstring& command = L"") {
    HWND host = nullptr;
    for (int i = 0; i < 40 && !host; ++i) {
        host = FindWindowW(kHostClass, nullptr);
        if (!host) Sleep(50);
    }
    if (!host) return false;
    std::wstring payload;
    if (!command.empty()) payload = L"#CMD:" + command;
    else if (paths.empty()) payload = L"#DIALOG";
    for (auto& p : paths) { payload += FullPath(p); payload += L'\n'; }
    DWORD pid = 0;
    GetWindowThreadProcessId(host, &pid);
    AllowSetForegroundWindow(pid);
    COPYDATASTRUCT cds = {kCopyDataTag, (DWORD)((payload.size() + 1) * sizeof(wchar_t)), (void*)payload.c_str()};
    DWORD_PTR res = 0;
    return SendMessageTimeoutW(host, WM_COPYDATA, 0, (LPARAM)&cds, SMTO_ABORTIFHUNG, 5000, &res) != 0;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    g_inst = hInst;
    std::vector<std::wstring> args;
    std::wstring command;  // taskbar menu tasks: /front /topmost /arrange /open /closeall
    {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        for (int i = 1; i < argc; ++i) {
            std::wstring a = argv[i];
            if (a == L"/front" || a == L"/topmost" || a == L"/arrange" || a == L"/open" || a == L"/closeall" || a == L"/paste") {
                command = a.substr(1);
                continue;
            }
            if (a.empty() || (a[0] == L'/' && a.size() <= 3)) continue;  // ignore switches like /n
            args.push_back(FullPath(a));
        }
        LocalFree(argv);
    }

    HANDLE mutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (ForwardToRunningInstance(args, command)) return 0;
        // primary seems dead; continue as a new primary
    } else if (!command.empty() && command != L"open" && command != L"paste") {
        return 0;  // nothing is open, so there is nothing to bring forward / arrange / close
    }

    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    InitDarkMenus();
    if (!WicInit()) {
        MessageBoxW(nullptr, T(L"Windows Imaging Component를 초기화할 수 없습니다."), APP_NAME, MB_ICONERROR);
        return 1;
    }

    wchar_t appdata[MAX_PATH] = {};
    SHGetFolderPathW(nullptr, CSIDL_APPDATA | CSIDL_FLAG_CREATE, nullptr, 0, appdata);
    g_dataDir = JoinPath(appdata, L"SmartViewer");
    CreateDirectoryW(g_dataDir.c_str(), nullptr);
    CreateDirectoryW(SessionsDir().c_str(), nullptr);
    InitLang();
    LoadSettings();

    HICON bigIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                      GetSystemMetrics(SM_CYICON), 0);
    HICON smallIcon = nullptr;
    if (FAILED(LoadIconMetric(hInst, MAKEINTRESOURCEW(1), LIM_SMALL, &smallIcon)))
        smallIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, 16, 16, 0);

    WNDCLASSEXW wc = {sizeof(wc)};
    wc.lpfnWndProc = HostProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kHostClass;
    wc.hIcon = bigIcon;
    RegisterClassExW(&wc);

    WNDCLASSEXW ic = {sizeof(ic)};
    ic.style = CS_DBLCLKS;
    ic.lpfnWndProc = ItemProc;
    ic.hInstance = hInst;
    ic.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    ic.lpszClassName = kItemClass;
    ic.hIcon = bigIcon;
    ic.hIconSm = smallIcon;
    RegisterClassExW(&ic);

    g_msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    g_msgTaskbarButtonCreated = RegisterWindowMessageW(L"TaskbarButtonCreated");
    {
        WNDCLASSEXW pc = {sizeof(pc)};
        pc.lpfnWndProc = ProxyProc;
        pc.hInstance = hInst;
        pc.lpszClassName = kProxyClass;
        pc.hIcon = bigIcon;
        pc.hIconSm = smallIcon;
        RegisterClassExW(&pc);
    }
    g_host = CreateWindowExW(WS_EX_TOOLWINDOW, kHostClass, L"Smart Viewer Host", WS_POPUP, 0, 0, 0, 0, nullptr,
                             nullptr, hInst, nullptr);
    if (!g_host) return 1;
    ApplyDarkMode(g_host);
    g_hotkeyOk = RegisterHotKey(g_host, HOTKEY_FRONT, MOD_CONTROL | MOD_ALT | 0x4000 /*MOD_NOREPEAT*/, VK_SPACE) != 0;
    BuildJumpList();

    memset(&g_nid, 0, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_host;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_APP_TRAY;
    g_nid.hIcon = smallIcon ? smallIcon : bigIcon;
    wcscpy(g_nid.szTip, L"Smart Viewer");
    if (!Shell_NotifyIconW(NIM_ADD, &g_nid)) g_nid.hWnd = nullptr;
    else {
        g_nid.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &g_nid);
    }

    {   // once a day, quietly: is there a newer version?
        long long now = (long long)time(nullptr);
        if (g_set.updateCheck && (now < g_set.lastCheck || now - g_set.lastCheck > 20 * 3600)) UpdCheckAsync(g_host, WM_APP_UPDATE, false);
    }

    if (command == L"paste") PostMessageW(g_host, WM_APP_PASTE, 0, 0);
    else if (args.empty()) PostMessageW(g_host, WM_APP_OPENDIALOG, 0, 0);
    else QueuePaths(args);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (mutex) { ReleaseMutex(mutex); CloseHandle(mutex); }
    CoUninitialize();
    return 0;
}
