// Smart Viewer - "Save with size / format" dialog (built in code, DPI aware)
#include "common.h"

int DpiOf(HWND hwnd) {
    typedef UINT(WINAPI * GetDpiForWindowFn)(HWND);
    static GetDpiForWindowFn fn = (GetDpiForWindowFn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (fn && hwnd) {
        UINT d = fn(hwnd);
        if (d) return (int)d;
    }
    HDC dc = GetDC(nullptr);
    int d = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    return d ? d : 96;
}

namespace {
enum { IDC_FMT = 1001, IDC_W, IDC_H, IDC_PCT, IDC_KEEP, IDC_QUAL, IDC_QUALLBL };

struct DlgState {
    int srcW, srcH;
    ExportOptions* opt;
    bool done = false, accepted = false, guard = false;
    HFONT font = nullptr;
    HWND hwnd = nullptr;
};

int GetInt(HWND dlg, int id) {
    wchar_t b[32] = {};
    GetDlgItemTextW(dlg, id, b, 32);
    return _wtoi(b);
}
double GetDbl(HWND dlg, int id) {
    wchar_t b[32] = {};
    GetDlgItemTextW(dlg, id, b, 32);
    return wcstod(b, nullptr);
}
void SetInt(HWND dlg, int id, int v) {
    wchar_t b[32];
    swprintf(b, 32, L"%d", v);
    SetDlgItemTextW(dlg, id, b);
}
void SetPct(HWND dlg, double v) {
    wchar_t b[32];
    if (std::fabs(v - std::round(v)) < 0.05) swprintf(b, 32, L"%d", (int)std::lround(v));
    else swprintf(b, 32, L"%.1f", v);
    SetDlgItemTextW(dlg, IDC_PCT, b);
}

void UpdateQualityEnable(HWND dlg) {
    int sel = (int)SendDlgItemMessageW(dlg, IDC_FMT, CB_GETCURSEL, 0, 0);
    BOOL jpg = (sel == (int)Fmt::JPG);
    EnableWindow(GetDlgItem(dlg, IDC_QUAL), jpg);
    EnableWindow(GetDlgItem(dlg, IDC_QUALLBL), jpg);
}

LRESULT CALLBACK DlgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    DlgState* st = (DlgState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            auto cs = (CREATESTRUCTW*)lp;
            st = (DlgState*)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            int dpi = DpiOf(hwnd);
            auto S = [dpi](int v) { return MulDiv(v, dpi, 96); };
            st->font = CreateFontW(-MulDiv(9, dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                   CLEARTYPE_QUALITY, 0, L"Malgun Gothic");
            HINSTANCE hi = cs->hInstance;
            auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, DWORD ex = 0) {
                HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), hwnd,
                                         (HMENU)(INT_PTR)id, hi, nullptr);
                SendMessageW(c, WM_SETFONT, (WPARAM)st->font, TRUE);
                return c;
            };
            mk(L"STATIC", T(L"저장 형식"), SS_LEFT, 18, 20, 90, 20, -1);
            HWND cb = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 112, 16, 210, 220, IDC_FMT);
            const wchar_t* names[] = {T(L"PNG  (투명 유지)"), T(L"JPG  (사진, 작은 용량)"), L"BMP", L"TIFF", T(L"GIF  (256색)"),
                                      T(L"ICO  (아이콘 16~256px)")};
            for (auto n : names) SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)n);
            SendMessageW(cb, CB_SETCURSEL, (WPARAM)st->opt->fmt, 0);

            mk(L"STATIC", T(L"너비 (px)"), SS_LEFT, 18, 56, 90, 20, -1);
            mk(L"EDIT", L"", ES_NUMBER | WS_TABSTOP | ES_AUTOHSCROLL, 112, 52, 96, 24, IDC_W, WS_EX_CLIENTEDGE);
            mk(L"STATIC", T(L"높이 (px)"), SS_LEFT, 18, 88, 90, 20, -1);
            mk(L"EDIT", L"", ES_NUMBER | WS_TABSTOP | ES_AUTOHSCROLL, 112, 84, 96, 24, IDC_H, WS_EX_CLIENTEDGE);
            mk(L"STATIC", T(L"배율 (%)"), SS_LEFT, 18, 120, 90, 20, -1);
            mk(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 112, 116, 96, 24, IDC_PCT, WS_EX_CLIENTEDGE);
            HWND keep = mk(L"BUTTON", T(L"비율 유지"), BS_AUTOCHECKBOX | WS_TABSTOP, 222, 70, 110, 22, IDC_KEEP);
            SendMessageW(keep, BM_SETCHECK, BST_CHECKED, 0);
            mk(L"STATIC", T(L"JPG 품질"), SS_LEFT, 18, 152, 90, 20, IDC_QUALLBL);
            mk(L"EDIT", L"", ES_NUMBER | WS_TABSTOP, 112, 148, 96, 24, IDC_QUAL, WS_EX_CLIENTEDGE);
            mk(L"STATIC", L"(1 ~ 100)", SS_LEFT, 222, 152, 100, 20, -1);
            wchar_t info[160];
            swprintf(info, 160, T(L"원본(현재 방향): %d × %d px  ·  회전/반전 상태 그대로 저장"), st->srcW, st->srcH);
            mk(L"STATIC", info, SS_LEFT, 18, 186, 320, 20, -1);
            mk(L"BUTTON", T(L"저장…"), BS_DEFPUSHBUTTON | WS_TABSTOP, 150, 218, 88, 30, IDOK);
            mk(L"BUTTON", T(L"취소"), BS_PUSHBUTTON | WS_TABSTOP, 246, 218, 88, 30, IDCANCEL);

            st->guard = true;
            SetInt(hwnd, IDC_W, st->opt->width);
            SetInt(hwnd, IDC_H, st->opt->height);
            SetPct(hwnd, 100.0 * st->opt->width / st->srcW);
            SetInt(hwnd, IDC_QUAL, st->opt->quality);
            st->guard = false;
            UpdateQualityEnable(hwnd);
            SetFocus(GetDlgItem(hwnd, IDC_W));
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORDLG: {
            SetBkMode((HDC)wp, TRANSPARENT);
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        case WM_COMMAND: {
            if (!st) break;
            int id = LOWORD(wp), code = HIWORD(wp);
            if (id == IDC_FMT && code == CBN_SELCHANGE) { UpdateQualityEnable(hwnd); return 0; }
            if (code == EN_CHANGE && !st->guard) {
                bool keep = IsDlgButtonChecked(hwnd, IDC_KEEP) == BST_CHECKED;
                st->guard = true;
                if (id == IDC_W) {
                    int w = GetInt(hwnd, IDC_W);
                    if (w > 0) {
                        if (keep) SetInt(hwnd, IDC_H, std::max(1, (int)std::lround((double)w * st->srcH / st->srcW)));
                        SetPct(hwnd, 100.0 * w / st->srcW);
                    }
                } else if (id == IDC_H) {
                    int h = GetInt(hwnd, IDC_H);
                    if (h > 0) {
                        if (keep) {
                            int w = std::max(1, (int)std::lround((double)h * st->srcW / st->srcH));
                            SetInt(hwnd, IDC_W, w);
                            SetPct(hwnd, 100.0 * w / st->srcW);
                        }
                    }
                } else if (id == IDC_PCT) {
                    double p = GetDbl(hwnd, IDC_PCT);
                    if (p > 0) {
                        SetInt(hwnd, IDC_W, std::max(1, (int)std::lround(st->srcW * p / 100.0)));
                        SetInt(hwnd, IDC_H, std::max(1, (int)std::lround(st->srcH * p / 100.0)));
                    }
                }
                st->guard = false;
                return 0;
            }
            if (id == IDOK) {
                int w = GetInt(hwnd, IDC_W), h = GetInt(hwnd, IDC_H), q = GetInt(hwnd, IDC_QUAL);
                if (w < 1 || h < 1 || w > 30000 || h > 30000) {
                    MessageBoxW(hwnd, T(L"너비와 높이는 1 ~ 30000 사이로 입력해 주세요."), APP_NAME, MB_ICONWARNING);
                    return 0;
                }
                st->opt->fmt = (Fmt)SendDlgItemMessageW(hwnd, IDC_FMT, CB_GETCURSEL, 0, 0);
                st->opt->width = w;
                st->opt->height = h;
                st->opt->quality = std::max(1, std::min(100, q ? q : 92));
                st->accepted = true;
                st->done = true;
                return 0;
            }
            if (id == IDCANCEL) { st->done = true; return 0; }
            break;
        }
        case WM_CLOSE:
            if (st) st->done = true;
            return 0;
        case WM_DESTROY:
            if (st) st->done = true;
            if (st && st->font) { DeleteObject(st->font); st->font = nullptr; }
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
}  // namespace

bool ShowExportDialog(HWND owner, int srcW, int srcH, ExportOptions& opt) {
    static bool registered = false;
    HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc = {sizeof(wc)};
        wc.lpfnWndProc = DlgProc;
        wc.hInstance = hi;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
        wc.lpszClassName = L"SmartViewerExportDlg";
        wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
        RegisterClassExW(&wc);
        registered = true;
    }
    DlgState st;
    st.srcW = std::max(1, srcW);
    st.srcH = std::max(1, srcH);
    st.opt = &opt;
    if (opt.width <= 0) opt.width = srcW;
    if (opt.height <= 0) opt.height = srcH;

    int dpi = DpiOf(owner);
    RECT rc = {0, 0, MulDiv(350, dpi, 96), MulDiv(266, dpi, 96)};
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex = WS_EX_DLGMODALFRAME | WS_EX_TOPMOST;
    AdjustWindowRectEx(&rc, style, FALSE, ex);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    POINT pt;
    GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    int x = std::max((int)mi.rcWork.left, std::min((int)pt.x - w / 2, (int)(mi.rcWork.right - w)));
    int y = std::max((int)mi.rcWork.top, std::min((int)pt.y - h / 3, (int)(mi.rcWork.bottom - h)));

    HWND dlg = CreateWindowExW(ex, L"SmartViewerExportDlg", T(L"크기·형식 지정하여 저장"), style, x, y, w, h, owner,
                               nullptr, hi, &st);
    if (!dlg) return false;
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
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
    if (owner) EnableWindow(owner, TRUE);
    DestroyWindow(dlg);
    if (owner) SetForegroundWindow(owner);
    if (quit) PostQuitMessage(0);
    return st.accepted;
}
