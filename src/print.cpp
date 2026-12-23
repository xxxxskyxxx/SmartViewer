// Smart Viewer - print dialog with a live page preview
//  * one image: fit to the paper or an exact size in mm
//  * several images: the on-screen arrangement on one page, or one image per page
#include "common.h"
#include <winspool.h>

namespace {
enum {
    IDC_PRN = 2001, IDC_PROPS, IDC_PAPER,
    IDC_OR_AUTO, IDC_OR_PORT, IDC_OR_LAND,
    IDC_LAY_BOARD, IDC_LAY_EACH,
    IDC_SZ_FIT, IDC_SZ_SET, IDC_W, IDC_H,
    IDC_MARGIN, IDC_COPIES, IDC_INFO,
    IDC_PG_PREV, IDC_PG_NEXT, IDC_PG_LBL,
};
const int kMaxSide = 6000;  // longest side of a bitmap sent to the printer

// remembered for the rest of the session
int s_orient = 0;           // 0 auto, 1 portrait, 2 landscape
int s_layout = 0;           // 0 arrangement on one page, 1 one image per page
double s_margin = 10;       // mm
std::wstring s_printer;
std::vector<BYTE> s_dm;     // DEVMODE of s_printer (with the user's paper settings)

struct Metrics {
    bool ok = false;
    double pw = 210, ph = 297;                       // paper, mm
    double px0 = 0, py0 = 0, px1 = 210, py1 = 297;   // printable area, mm
    int dpix = 600, dpiy = 600, offx = 0, offy = 0;  // device pixels
    std::wstring paper;
};
struct Placed { int piece; double x, y, w, h; };      // mm on the paper

struct St {
    PrintRequest* rq = nullptr;
    HWND hwnd = nullptr;
    HFONT font = nullptr;
    bool done = false, accepted = false, guard = false;
    bool fixed = false;       // size: false = fit to the paper, true = width/height in mm
    double wmm = 0;           // chosen width when fixed
    int copies = 1;
    int page = 0;
    std::vector<Pixels> thumbs;
    std::vector<std::wstring> printers;
    Metrics m;
    RECT prev{};
};

std::wstring Fmt1(double v) {
    wchar_t b[32];
    if (std::fabs(v - std::round(v)) < 0.05) swprintf(b, 32, L"%d", (int)std::lround(v));
    else swprintf(b, 32, L"%.1f", v);
    return b;
}
double GetNum(HWND dlg, int id) {
    wchar_t b[32] = {};
    GetDlgItemTextW(dlg, id, b, 32);
    return wcstod(b, nullptr);
}
void SetText(HWND dlg, int id, const std::wstring& s) { SetDlgItemTextW(dlg, id, s.c_str()); }

// ---------------------------------------------------------------- printers
void ListPrinters(std::vector<std::wstring>& out) {
    out.clear();
    DWORD need = 0, n = 0;
    const DWORD flags = PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS;
    EnumPrintersW(flags, nullptr, 4, nullptr, 0, &need, &n);
    if (!need) return;
    std::vector<BYTE> buf(need);
    if (!EnumPrintersW(flags, nullptr, 4, buf.data(), need, &need, &n)) return;
    auto* pi = (PRINTER_INFO_4W*)buf.data();
    for (DWORD i = 0; i < n; ++i)
        if (pi[i].pPrinterName) out.push_back(pi[i].pPrinterName);
}
std::wstring DefaultPrinter() {
    DWORD n = 0;
    GetDefaultPrinterW(nullptr, &n);
    if (!n) return L"";
    std::wstring s(n, L'\0');
    if (!GetDefaultPrinterW(&s[0], &n)) return L"";
    s.resize(wcslen(s.c_str()));
    return s;
}
// Loads the printer's default DEVMODE; with prompt = true shows the driver's own settings window.
bool LoadDevMode(HWND owner, const std::wstring& name, std::vector<BYTE>& dm, bool prompt) {
    HANDLE hp = nullptr;
    if (!OpenPrinterW((LPWSTR)name.c_str(), &hp, nullptr)) return false;
    LONG size = DocumentPropertiesW(owner, hp, (LPWSTR)name.c_str(), nullptr, nullptr, 0);
    bool ok = false;
    if (size > 0) {
        std::vector<BYTE> out((size_t)size + 64);
        DWORD mode = DM_OUT_BUFFER;
        DEVMODEW* in = nullptr;
        if (prompt) {
            mode |= DM_IN_PROMPT;
            if (!dm.empty()) { in = (DEVMODEW*)dm.data(); mode |= DM_IN_BUFFER; }
        }
        LONG r = DocumentPropertiesW(owner, hp, (LPWSTR)name.c_str(), (DEVMODEW*)out.data(), in, mode);
        if (r == IDOK) { dm.swap(out); ok = true; }
    }
    ClosePrinter(hp);
    return ok;
}
std::vector<BYTE> DevModeFor(int orient) {
    std::vector<BYTE> d = s_dm;
    if (d.size() >= sizeof(DEVMODEW) - sizeof(DWORD) * 8) {
        auto* dm = (DEVMODEW*)d.data();
        if (orient) { dm->dmOrientation = (short)(orient == 2 ? DMORIENT_LANDSCAPE : DMORIENT_PORTRAIT); dm->dmFields |= DM_ORIENTATION; }
        dm->dmCopies = 1;  // copies are printed by us, page by page
        dm->dmFields |= DM_COPIES;
    }
    return d;
}
HDC MakeDC(bool ic, int orient) {
    if (s_printer.empty()) return nullptr;
    std::vector<BYTE> d = DevModeFor(orient);
    const DEVMODEW* dm = d.empty() ? nullptr : (const DEVMODEW*)d.data();
    return ic ? CreateICW(L"WINSPOOL", s_printer.c_str(), nullptr, dm)
              : CreateDCW(L"WINSPOOL", s_printer.c_str(), nullptr, dm);
}
Metrics Query(int orient) {
    Metrics m;
    HDC dc = MakeDC(true, orient);
    if (!dc) return m;
    m.dpix = std::max(1, GetDeviceCaps(dc, LOGPIXELSX));
    m.dpiy = std::max(1, GetDeviceCaps(dc, LOGPIXELSY));
    int pw = GetDeviceCaps(dc, PHYSICALWIDTH), ph = GetDeviceCaps(dc, PHYSICALHEIGHT);
    int hr = GetDeviceCaps(dc, HORZRES), vr = GetDeviceCaps(dc, VERTRES);
    m.offx = GetDeviceCaps(dc, PHYSICALOFFSETX);
    m.offy = GetDeviceCaps(dc, PHYSICALOFFSETY);
    DeleteDC(dc);
    if (pw <= 0 || ph <= 0) { pw = hr + 2 * m.offx; ph = vr + 2 * m.offy; }
    if (pw <= 0 || ph <= 0 || hr <= 0 || vr <= 0) return m;
    auto mmx = [&](double v) { return v * 25.4 / m.dpix; };
    auto mmy = [&](double v) { return v * 25.4 / m.dpiy; };
    m.pw = mmx(pw); m.ph = mmy(ph);
    m.px0 = mmx(m.offx); m.py0 = mmy(m.offy);
    m.px1 = mmx(m.offx + hr); m.py1 = mmy(m.offy + vr);
    std::vector<BYTE> d = DevModeFor(orient);
    if (!d.empty()) {
        auto* dm = (DEVMODEW*)d.data();
        if ((dm->dmFields & DM_FORMNAME) && dm->dmFormName[0]) m.paper = dm->dmFormName;
    }
    m.ok = true;
    return m;
}

// ---------------------------------------------------------------- layout
void Box(const PrintRequest& rq, int only, double& x, double& y, double& w, double& h) {
    if (only >= 0) { const auto& p = rq.pieces[only]; x = p.x; y = p.y; w = p.w; h = p.h; return; }
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for (auto& p : rq.pieces) {
        x0 = std::min(x0, p.x); y0 = std::min(y0, p.y);
        x1 = std::max(x1, p.x + p.w); y1 = std::max(y1, p.y + p.h);
    }
    x = x0; y = y0; w = std::max(1.0, x1 - x0); h = std::max(1.0, y1 - y0);
}
bool EachPage(const St& st) { return st.rq->pieces.size() > 1 && s_layout == 1; }
// aspect (w / h) of what the size boxes describe
double ContentAspect(const St& st) {
    double x, y, w, h;
    Box(*st.rq, EachPage(st) ? 0 : -1, x, y, w, h);
    return w / h;
}
int AutoOrient(const St& st) {
    if (EachPage(st)) {
        int land = 0;
        for (auto& p : st.rq->pieces) land += p.w > p.h ? 1 : -1;
        return land > 0 ? 2 : 1;
    }
    return ContentAspect(st) > 1.0 ? 2 : 1;
}
int Orient(const St& st) { return s_orient ? s_orient : AutoOrient(st); }

void Area(const Metrics& m, double& ax0, double& ay0, double& ax1, double& ay1) {
    double mg = std::max(0.0, s_margin);
    ax0 = std::max(mg, m.px0); ay0 = std::max(mg, m.py0);
    ax1 = std::min(m.pw - mg, m.px1); ay1 = std::min(m.ph - mg, m.py1);
    if (ax1 - ax0 < 10) { ax0 = m.px0; ax1 = m.px1; }
    if (ay1 - ay0 < 10) { ay0 = m.py0; ay1 = m.py1; }
}
// mm per board unit for one page's content
double Scale(const St& st, double bw, double bh) {
    double ax0, ay0, ax1, ay1;
    Area(st.m, ax0, ay0, ax1, ay1);
    if (st.fixed && st.wmm > 0) return st.wmm / bw;
    return std::min((ax1 - ax0) / bw, (ay1 - ay0) / bh);
}
void Layout(const St& st, std::vector<std::vector<Placed>>& pages) {
    pages.clear();
    double ax0, ay0, ax1, ay1;
    Area(st.m, ax0, ay0, ax1, ay1);
    auto place = [&](int only) {
        double bx, by, bw, bh;
        Box(*st.rq, only, bx, by, bw, bh);
        double k = Scale(st, bw, bh);
        double left = ax0 + ((ax1 - ax0) - bw * k) / 2, top = ay0 + ((ay1 - ay0) - bh * k) / 2;
        if (bw * k > ax1 - ax0) left = ax0;  // too big: keep the top-left corner on the paper
        if (bh * k > ay1 - ay0) top = ay0;
        std::vector<Placed> pg;
        for (int i = 0; i < (int)st.rq->pieces.size(); ++i) {
            if (only >= 0 && i != only) continue;
            const auto& p = st.rq->pieces[i];
            pg.push_back({i, left + (p.x - bx) * k, top + (p.y - by) * k, p.w * k, p.h * k});
        }
        pages.push_back(std::move(pg));
    };
    if (EachPage(st)) for (int i = 0; i < (int)st.rq->pieces.size(); ++i) place(i);
    else place(-1);
}

void OverWhite(Pixels& p) {
    for (auto& c : p.px) {
        uint32_t a = c >> 24;
        if (a == 255) continue;
        uint32_t inv = 255 - a;
        uint32_t b = std::min<uint32_t>(255, (c & 255) + inv), g = std::min<uint32_t>(255, ((c >> 8) & 255) + inv),
                 r = std::min<uint32_t>(255, ((c >> 16) & 255) + inv);
        c = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
}
void Blit(HDC dc, const Pixels& p, int x, int y, int w, int h) {
    if (p.empty() || w <= 0 || h <= 0) return;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = p.w;
    bi.bmiHeader.biHeight = -p.h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchDIBits(dc, x, y, w, h, 0, 0, p.w, p.h, p.px.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
}

// ---------------------------------------------------------------- UI state
void RefreshSizeBoxes(St& st) {
    std::vector<std::vector<Placed>> pages;
    Layout(st, pages);
    double w = 0, h = 0;
    if (!pages.empty() && !pages[0].empty()) {
        double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
        for (auto& p : pages[0]) { x0 = std::min(x0, p.x); y0 = std::min(y0, p.y); x1 = std::max(x1, p.x + p.w); y1 = std::max(y1, p.y + p.h); }
        w = x1 - x0; h = y1 - y0;
    }
    HWND hw = st.hwnd;
    if (!st.fixed) {
        st.guard = true;
        SetText(hw, IDC_W, Fmt1(w));
        SetText(hw, IDC_H, Fmt1(h));
        st.guard = false;
    }
    double ax0, ay0, ax1, ay1;
    Area(st.m, ax0, ay0, ax1, ay1);
    std::wstring paper = st.m.paper.empty() ? std::wstring(T(L"용지")) : st.m.paper;
    wchar_t b[256];
    swprintf(b, 256, T(L"%ls  %ls × %ls mm  ·  %ls"), paper.c_str(), Fmt1(st.m.pw).c_str(), Fmt1(st.m.ph).c_str(),
             Orient(st) == 2 ? T(L"가로") : T(L"세로"));
    SetText(hw, IDC_PAPER, b);
    std::wstring info;
    if (!st.m.ok) info = T(L"프린터 정보를 읽지 못했습니다. 다른 프린터를 골라 보세요.");
    else {
        swprintf(b, 256, T(L"인쇄 크기: %ls × %ls mm"), Fmt1(w).c_str(), Fmt1(h).c_str());
        info = b;
        if (EachPage(st)) info += T(L"  (첫 장 기준)");
        if (w > ax1 - ax0 + 0.5 || h > ay1 - ay0 + 0.5) info += T(L"\n용지보다 커서 일부가 잘립니다.");
        int n = (int)pages.size();
        swprintf(b, 256, T(L"\n%d쪽 × %d부"), n, st.copies);
        info += b;
    }
    SetText(hw, IDC_INFO, info);
    int n = (int)pages.size();
    st.page = std::max(0, std::min(st.page, n - 1));
    swprintf(b, 64, L"%d / %d", st.page + 1, std::max(1, n));
    SetText(hw, IDC_PG_LBL, b);
    EnableWindow(GetDlgItem(hw, IDC_PG_PREV), st.page > 0);
    EnableWindow(GetDlgItem(hw, IDC_PG_NEXT), st.page < n - 1);
    EnableWindow(GetDlgItem(hw, IDOK), st.m.ok);
    InvalidateRect(hw, &st.prev, FALSE);
}
void Requery(St& st) {
    st.m = Query(Orient(st));
    RefreshSizeBoxes(st);
}

void PaintPreview(St& st, HDC hdc) {
    RECT r = st.prev;
    int W = r.right - r.left, H = r.bottom - r.top;
    if (W <= 0 || H <= 0) return;
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
    HGDIOBJ old = SelectObject(mem, bmp);
    RECT all = {0, 0, W, H};
    HBRUSH bg = CreateSolidBrush(RGB(0x5A, 0x5D, 0x63));
    FillRect(mem, &all, bg);
    DeleteObject(bg);
    double k = std::min((W - 24.0) / st.m.pw, (H - 24.0) / st.m.ph);  // px per mm
    int pw = (int)std::lround(st.m.pw * k), ph = (int)std::lround(st.m.ph * k);
    int ox = (W - pw) / 2, oy = (H - ph) / 2;
    RECT shadow = {ox + 4, oy + 4, ox + pw + 4, oy + ph + 4};
    HBRUSH sb = CreateSolidBrush(RGB(0x3A, 0x3C, 0x40));
    FillRect(mem, &shadow, sb);
    DeleteObject(sb);
    RECT paper = {ox, oy, ox + pw, oy + ph};
    FillRect(mem, &paper, (HBRUSH)GetStockObject(WHITE_BRUSH));
    // printable area / margin guide
    double ax0, ay0, ax1, ay1;
    Area(st.m, ax0, ay0, ax1, ay1);
    HPEN pen = CreatePen(PS_DOT, 1, RGB(0xB8, 0xC4, 0xE0));
    HGDIOBJ op = SelectObject(mem, pen);
    HGDIOBJ ob = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, ox + (int)(ax0 * k), oy + (int)(ay0 * k), ox + (int)(ax1 * k), oy + (int)(ay1 * k));
    SelectObject(mem, ob);
    SelectObject(mem, op);
    DeleteObject(pen);
    // images, clipped to the paper
    std::vector<std::vector<Placed>> pages;
    Layout(st, pages);
    if (st.page < (int)pages.size()) {
        HRGN clip = CreateRectRgn(paper.left, paper.top, paper.right, paper.bottom);
        SelectClipRgn(mem, clip);
        for (auto& p : pages[st.page]) {
            const Pixels& t = st.thumbs[p.piece];
            Blit(mem, t, ox + (int)std::lround(p.x * k), oy + (int)std::lround(p.y * k),
                 std::max(1, (int)std::lround(p.w * k)), std::max(1, (int)std::lround(p.h * k)));
        }
        SelectClipRgn(mem, nullptr);
        DeleteObject(clip);
    }
    BitBlt(hdc, r.left, r.top, W, H, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

bool DoPrint(St& st) {
    std::vector<std::vector<Placed>> pages;
    Layout(st, pages);
    int orient = Orient(st);
    HDC dc = MakeDC(false, orient);
    if (!dc) { MessageBoxW(st.hwnd, T(L"프린터를 열 수 없습니다."), APP_NAME, MB_ICONERROR | MB_TOPMOST); return false; }
    Metrics m = st.m;
    DOCINFOW di = {sizeof(di)};
    di.lpszDocName = st.rq->docName.c_str();
    bool ok = StartDocW(dc, &di) > 0;
    HCURSOR oc = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    for (int c = 0; ok && c < st.copies; ++c) {
        for (auto& pg : pages) {
            if (StartPage(dc) <= 0) { ok = false; break; }
            for (auto& p : pg) {
                int x = (int)std::lround(p.x * m.dpix / 25.4) - m.offx, y = (int)std::lround(p.y * m.dpiy / 25.4) - m.offy;
                int w = std::max(1, (int)std::lround(p.w * m.dpix / 25.4)), h = std::max(1, (int)std::lround(p.h * m.dpiy / 25.4));
                double f = std::min(1.0, (double)kMaxSide / std::max(w, h));
                Pixels px;
                if (!st.rq->pieces[p.piece].get(std::max(1, (int)(w * f)), std::max(1, (int)(h * f)), px) || px.empty()) continue;
                OverWhite(px);
                Blit(dc, px, x, y, w, h);
            }
            if (EndPage(dc) <= 0) { ok = false; break; }
        }
    }
    if (ok) EndDoc(dc); else AbortDoc(dc);
    DeleteDC(dc);
    SetCursor(oc);
    if (!ok) MessageBoxW(st.hwnd, T(L"인쇄하지 못했습니다. 프린터 상태를 확인해 주세요."), APP_NAME, MB_ICONERROR | MB_TOPMOST);
    return ok;
}

void SelectPrinter(St& st, int idx) {
    if (idx < 0 || idx >= (int)st.printers.size()) return;
    s_printer = st.printers[idx];
    s_dm.clear();
    LoadDevMode(st.hwnd, s_printer, s_dm, false);
    Requery(st);
}

LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    St* st = (St*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            auto cs = (CREATESTRUCTW*)lp;
            st = (St*)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            int dpi = DpiOf(hwnd);
            auto S = [dpi](int v) { return MulDiv(v, dpi, 96); };
            st->font = CreateFontW(-MulDiv(9, dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                                   L"Malgun Gothic");
            HINSTANCE hi = cs->hInstance;
            auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, DWORD ex = 0) {
                HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), hwnd,
                                         (HMENU)(INT_PTR)id, hi, nullptr);
                SendMessageW(c, WM_SETFONT, (WPARAM)st->font, TRUE);
                return c;
            };
            const bool multi = st->rq->pieces.size() > 1;
            int y = 16;
            mk(L"STATIC", T(L"프린터"), SS_LEFT, 18, y + 4, 70, 20, -1);
            HWND cb = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 92, y, 236, 300, IDC_PRN);
            y += 32;
            mk(L"BUTTON", T(L"용지·프린터 설정…"), BS_PUSHBUTTON | WS_TABSTOP, 92, y, 236, 26, IDC_PROPS);
            y += 32;
            mk(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, 92, y, 236, 20, IDC_PAPER);
            y += 30;
            mk(L"STATIC", T(L"방향"), SS_LEFT, 18, y + 2, 70, 20, -1);
            mk(L"BUTTON", T(L"자동"), BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 92, y, 70, 22, IDC_OR_AUTO);
            mk(L"BUTTON", T(L"세로"), BS_AUTORADIOBUTTON, 164, y, 70, 22, IDC_OR_PORT);
            mk(L"BUTTON", T(L"가로"), BS_AUTORADIOBUTTON, 236, y, 70, 22, IDC_OR_LAND);
            CheckRadioButton(hwnd, IDC_OR_AUTO, IDC_OR_LAND, IDC_OR_AUTO + s_orient);
            y += 32;
            if (multi) {
                mk(L"STATIC", T(L"구성"), SS_LEFT, 18, y + 2, 70, 20, -1);
                mk(L"BUTTON", T(L"화면 배치 그대로 한 장에"), BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 92, y, 236, 22, IDC_LAY_BOARD);
                mk(L"BUTTON", T(L"이미지마다 한 장씩"), BS_AUTORADIOBUTTON, 92, y + 24, 236, 22, IDC_LAY_EACH);
                CheckRadioButton(hwnd, IDC_LAY_BOARD, IDC_LAY_EACH, IDC_LAY_BOARD + s_layout);
                y += 58;
            }
            mk(L"STATIC", T(L"크기"), SS_LEFT, 18, y + 2, 70, 20, -1);
            mk(L"BUTTON", T(L"용지에 맞춤"), BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 92, y, 110, 22, IDC_SZ_FIT);
            mk(L"BUTTON", T(L"크기 지정"), BS_AUTORADIOBUTTON, 206, y, 110, 22, IDC_SZ_SET);
            CheckRadioButton(hwnd, IDC_SZ_FIT, IDC_SZ_SET, IDC_SZ_FIT);
            y += 28;
            mk(L"STATIC", T(L"너비"), SS_LEFT, 92, y + 4, 36, 20, -1);
            mk(L"EDIT", L"", WS_GROUP | WS_TABSTOP | ES_AUTOHSCROLL, 128, y, 62, 24, IDC_W, WS_EX_CLIENTEDGE);
            mk(L"STATIC", T(L"높이"), SS_LEFT, 200, y + 4, 36, 20, -1);
            mk(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 236, y, 62, 24, IDC_H, WS_EX_CLIENTEDGE);
            mk(L"STATIC", L"mm", SS_LEFT, 302, y + 4, 30, 20, -1);
            y += 32;
            mk(L"STATIC", T(L"여백"), SS_LEFT, 18, y + 4, 70, 20, -1);
            mk(L"EDIT", Fmt1(s_margin).c_str(), WS_TABSTOP | ES_AUTOHSCROLL, 92, y, 62, 24, IDC_MARGIN, WS_EX_CLIENTEDGE);
            mk(L"STATIC", L"mm", SS_LEFT, 158, y + 4, 30, 20, -1);
            mk(L"STATIC", T(L"매수"), SS_LEFT, 200, y + 4, 36, 20, -1);
            mk(L"EDIT", L"1", ES_NUMBER | WS_TABSTOP, 236, y, 62, 24, IDC_COPIES, WS_EX_CLIENTEDGE);
            y += 36;
            mk(L"STATIC", L"", SS_LEFT, 18, y, 310, 58, IDC_INFO);
            int bottom = std::max(y + 66, 400);
            mk(L"BUTTON", T(L"인쇄"), BS_DEFPUSHBUTTON | WS_TABSTOP, 148, bottom, 88, 30, IDOK);
            mk(L"BUTTON", T(L"취소"), BS_PUSHBUTTON | WS_TABSTOP, 240, bottom, 88, 30, IDCANCEL);
            // preview on the right
            st->prev = {S(346), S(16), S(706), S(bottom - 6)};
            mk(L"BUTTON", L"◀", BS_PUSHBUTTON, 346, bottom, 40, 30, IDC_PG_PREV);
            mk(L"STATIC", L"", SS_CENTER, 390, bottom + 6, 272, 20, IDC_PG_LBL);
            mk(L"BUTTON", L"▶", BS_PUSHBUTTON, 666, bottom, 40, 30, IDC_PG_NEXT);
            // window height follows the content
            RECT rc = {0, 0, S(724), S(bottom + 46)};
            AdjustWindowRectEx(&rc, GetWindowLongW(hwnd, GWL_STYLE), FALSE, GetWindowLongW(hwnd, GWL_EXSTYLE));
            SetWindowPos(hwnd, nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

            ListPrinters(st->printers);
            if (s_printer.empty()) s_printer = DefaultPrinter();
            int sel = -1;
            for (int i = 0; i < (int)st->printers.size(); ++i) {
                SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)st->printers[i].c_str());
                if (_wcsicmp(st->printers[i].c_str(), s_printer.c_str()) == 0) sel = i;
            }
            if (sel < 0 && !st->printers.empty()) sel = 0;
            if (sel >= 0) {
                SendMessageW(cb, CB_SETCURSEL, sel, 0);
                if (_wcsicmp(st->printers[sel].c_str(), s_printer.c_str()) != 0 || s_dm.empty()) {
                    s_printer = st->printers[sel];
                    s_dm.clear();
                    LoadDevMode(hwnd, s_printer, s_dm, false);
                }
            } else {
                s_printer.clear();
            }
            Requery(*st);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (st) PaintPreview(*st, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORDLG:
            SetBkMode((HDC)wp, TRANSPARENT);
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        case WM_COMMAND: {
            if (!st) break;
            int id = LOWORD(wp), code = HIWORD(wp);
            if (id == IDC_PRN && code == CBN_SELCHANGE) {
                SelectPrinter(*st, (int)SendDlgItemMessageW(hwnd, IDC_PRN, CB_GETCURSEL, 0, 0));
                return 0;
            }
            if (id == IDC_PROPS) {
                if (s_printer.empty()) return 0;
                std::vector<BYTE> d = DevModeFor(Orient(*st));
                if (LoadDevMode(hwnd, s_printer, d, true)) {
                    s_dm = d;
                    auto* dm = (DEVMODEW*)s_dm.data();
                    if (dm->dmFields & DM_ORIENTATION) {  // the driver window decides the orientation now
                        s_orient = dm->dmOrientation == DMORIENT_LANDSCAPE ? 2 : 1;
                        CheckRadioButton(hwnd, IDC_OR_AUTO, IDC_OR_LAND, IDC_OR_AUTO + s_orient);
                    }
                    Requery(*st);
                }
                return 0;
            }
            if (code == BN_CLICKED && id >= IDC_OR_AUTO && id <= IDC_OR_LAND) { s_orient = id - IDC_OR_AUTO; Requery(*st); return 0; }
            if (code == BN_CLICKED && (id == IDC_LAY_BOARD || id == IDC_LAY_EACH)) {
                s_layout = id - IDC_LAY_BOARD;
                st->page = 0;
                if (st->fixed) {  // keep the width, the aspect changes with the layout
                    st->guard = true;
                    SetText(hwnd, IDC_H, Fmt1(st->wmm / ContentAspect(*st)));
                    st->guard = false;
                }
                Requery(*st);
                return 0;
            }
            if (code == BN_CLICKED && (id == IDC_SZ_FIT || id == IDC_SZ_SET)) {
                st->fixed = id == IDC_SZ_SET;
                if (st->fixed) {
                    st->wmm = GetNum(hwnd, IDC_W);
                    SetFocus(GetDlgItem(hwnd, IDC_W));
                    SendDlgItemMessageW(hwnd, IDC_W, EM_SETSEL, 0, -1);
                }
                RefreshSizeBoxes(*st);
                return 0;
            }
            if (code == EN_CHANGE && !st->guard) {
                if (id == IDC_W || id == IDC_H) {
                    double v = GetNum(hwnd, id);
                    if (v <= 0) return 0;
                    double asp = ContentAspect(*st);
                    st->guard = true;
                    if (id == IDC_W) { st->wmm = v; SetText(hwnd, IDC_H, Fmt1(v / asp)); }
                    else { st->wmm = v * asp; SetText(hwnd, IDC_W, Fmt1(st->wmm)); }
                    st->guard = false;
                    if (!st->fixed) { st->fixed = true; CheckRadioButton(hwnd, IDC_SZ_FIT, IDC_SZ_SET, IDC_SZ_SET); }
                    RefreshSizeBoxes(*st);
                } else if (id == IDC_MARGIN) {
                    double v = GetNum(hwnd, IDC_MARGIN);
                    if (v >= 0 && v <= 60) { s_margin = v; RefreshSizeBoxes(*st); }
                } else if (id == IDC_COPIES) {
                    st->copies = std::max(1, std::min(99, (int)GetNum(hwnd, IDC_COPIES)));
                    RefreshSizeBoxes(*st);
                }
                return 0;
            }
            if (id == IDC_PG_PREV) { st->page--; RefreshSizeBoxes(*st); return 0; }
            if (id == IDC_PG_NEXT) { st->page++; RefreshSizeBoxes(*st); return 0; }
            if (id == IDOK) {
                if (!st->m.ok) return 0;
                if (st->fixed && st->wmm <= 0) {
                    MessageBoxW(hwnd, T(L"너비 또는 높이를 mm로 입력해 주세요."), APP_NAME, MB_ICONWARNING | MB_TOPMOST);
                    return 0;
                }
                if (DoPrint(*st)) { st->accepted = true; st->done = true; }
                return 0;
            }
            if (id == IDCANCEL) { st->done = true; return 0; }
            break;
        }
        case WM_CLOSE:
            if (st) st->done = true;
            return 0;
        case WM_DESTROY:
            if (st && st->font) { DeleteObject(st->font); st->font = nullptr; }
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
}  // namespace

bool ShowPrintDialog(PrintRequest& rq) {
    if (rq.pieces.empty()) return false;
    static bool registered = false;
    HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc = {sizeof(wc)};
        wc.lpfnWndProc = Proc;
        wc.hInstance = hi;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
        wc.lpszClassName = L"SmartViewerPrintDlg";
        wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
        RegisterClassExW(&wc);
        registered = true;
    }
    St st;
    st.rq = &rq;
    HCURSOR oc = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    st.thumbs.resize(rq.pieces.size());
    for (size_t i = 0; i < rq.pieces.size(); ++i) {
        const auto& p = rq.pieces[i];
        double f = std::min(1.0, 520.0 / std::max(p.w, p.h));
        if (rq.pieces[i].get(std::max(1, (int)(p.w * f)), std::max(1, (int)(p.h * f)), st.thumbs[i])) OverWhite(st.thumbs[i]);
    }
    SetCursor(oc);

    int dpi = DpiOf(rq.owner);
    RECT rc = {0, 0, MulDiv(724, dpi, 96), MulDiv(460, dpi, 96)};
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex = WS_EX_DLGMODALFRAME | WS_EX_TOPMOST;
    AdjustWindowRectEx(&rc, style, FALSE, ex);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    POINT pt;
    GetCursorPos(&pt);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
    int y = mi.rcWork.top + std::max(0, (int)((mi.rcWork.bottom - mi.rcWork.top) - h) / 3);

    HWND dlg = CreateWindowExW(ex, L"SmartViewerPrintDlg", T(L"인쇄"), style, x, y, w, h, rq.owner, nullptr, hi, &st);
    if (!dlg) return false;
    if (rq.owner) EnableWindow(rq.owner, FALSE);
    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
    if (st.printers.empty())
        MessageBoxW(dlg, T(L"설치된 프린터가 없습니다.\nWindows 설정 → 블루투스 및 장치 → 프린터 및 스캐너에서 추가해 주세요."), APP_NAME,
                    MB_ICONWARNING | MB_TOPMOST);
    MSG msg;
    bool quit = false;
    while (!st.done) {
        BOOL r = GetMessageW(&msg, nullptr, 0, 0);
        if (r <= 0) { quit = true; break; }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { st.done = true; continue; }
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (rq.owner) EnableWindow(rq.owner, TRUE);
    DestroyWindow(dlg);
    if (rq.owner) SetForegroundWindow(rq.owner);
    if (quit) PostQuitMessage(0);
    return st.accepted;
}
