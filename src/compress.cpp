// Smart Viewer - "Reduce file size" dialog: same pixel size, adjustable compression,
// live size estimate, per-step size table, and live quality preview in the image window.
#include "common.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>

std::wstring FormatBytes(ULONGLONG b) {
    wchar_t buf[64];
    if (b < 1024) swprintf(buf, 64, L"%llu B", (unsigned long long)b);
    else if (b < 1024ULL * 1024) swprintf(buf, 64, L"%.1f KB", b / 1024.0);
    else if (b < 1024ULL * 1024 * 1024) swprintf(buf, 64, L"%.2f MB", b / (1024.0 * 1024.0));
    else swprintf(buf, 64, L"%.2f GB", b / (1024.0 * 1024.0 * 1024.0));
    return buf;
}

namespace {

enum Kind { K_JPG = 0, K_PNG8 = 1, K_PNG = 2 };
enum { IDC_KIND = 2001, IDC_SLIDER, IDC_VALUE, IDC_VALUELBL, IDC_RESULT, IDC_RESULT2, IDC_PREVIEW, IDC_TABLE, IDC_INFO, IDC_TABLELBL };
enum : UINT { WM_CMP_TABLE = WM_APP + 40, WM_CMP_CURRENT };
enum : UINT_PTR { TIMER_DEBOUNCE = 7 };

struct Result {
    int gen = 0;
    int kind = 0, param = 0;
    bool ok = false;
    size_t size = 0;
    std::vector<BYTE> bytes;
    Pixels preview;
};

bool Encode(const Pixels& img, int kind, int param, std::vector<BYTE>& out) {
    switch (kind) {
        case K_JPG: return EncodeBytes(img, Fmt::JPG, param, 0, out);
        case K_PNG8: return EncodeBytes(img, Fmt::PNG, 100, param, out);
        default: return EncodeBytes(img, Fmt::PNG, 100, 0, out);
    }
}

struct Shared {
    std::mutex m;
    std::condition_variable cv;
    bool quit = false;
    HWND dlg = nullptr;
    std::shared_ptr<const Pixels> img;
    // live request (priority)
    bool curPending = false;
    int curGen = 0, curKind = 0, curParam = 0;
    bool curPreview = true;
    // table requests
    int tableGen = 0, tableKind = 0;
    std::vector<int> tableParams;
    size_t tableNext = 0;
};

void WorkerMain(Shared* s) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    WicInit();
    for (;;) {
        std::unique_lock<std::mutex> lk(s->m);
        s->cv.wait(lk, [&] { return s->quit || s->curPending || s->tableNext < s->tableParams.size(); });
        if (s->quit) break;
        std::shared_ptr<const Pixels> img = s->img;
        HWND dlg = s->dlg;
        if (s->curPending) {
            auto* r = new Result();
            r->gen = s->curGen;
            r->kind = s->curKind;
            r->param = s->curParam;
            bool pv = s->curPreview;
            s->curPending = false;
            lk.unlock();
            r->ok = Encode(*img, r->kind, r->param, r->bytes);
            r->size = r->bytes.size();
            if (r->ok && pv) DecodeBytes(r->bytes, r->preview);
            if (!PostMessageW(dlg, WM_CMP_CURRENT, 0, (LPARAM)r)) delete r;
            continue;
        }
        auto* r = new Result();
        r->gen = s->tableGen;
        r->kind = s->tableKind;
        size_t idx = s->tableNext++;
        r->param = s->tableParams[idx];
        lk.unlock();
        std::vector<BYTE> bytes;
        r->ok = Encode(*img, r->kind, r->param, bytes);
        r->size = bytes.size();
        if (!PostMessageW(dlg, WM_CMP_TABLE, (WPARAM)idx, (LPARAM)r)) delete r;
    }
    WicShutdown();
    CoUninitialize();
}

struct Row { int param; bool done = false; bool ok = false; size_t size = 0; };

struct Dlg {
    CompressRequest* req = nullptr;
    HWND hwnd = nullptr;
    HFONT font = nullptr, bold = nullptr, big = nullptr;
    Shared sh;
    std::thread worker;
    int kind = K_JPG;
    int jpgQ = 80, pngColors = 128;
    int gen = 0;
    std::vector<Row> rows;
    std::unique_ptr<Result> last;  // last live result
    bool done = false, accepted = false;
    int dpi = 96;
    int S(int v) const { return MulDiv(v, dpi, 96); }
};

const int kJpgSteps[] = {95, 90, 85, 80, 75, 70, 60, 50, 40, 30, 20, 10};
const int kPngSteps[] = {256, 192, 128, 96, 64, 48, 32, 16, 8};

int CurParam(Dlg* d) { return d->kind == K_JPG ? d->jpgQ : d->kind == K_PNG8 ? d->pngColors : 0; }

std::wstring ParamText(int kind, int param) {
    wchar_t b[48];
    if (kind == K_JPG) swprintf(b, 48, T(L"품질 %d"), param);
    else if (kind == K_PNG8) swprintf(b, 48, T(L"%d색"), param);
    else swprintf(b, 48, T(L"무손실 최적화"));
    return b;
}

std::wstring Reduction(Dlg* d, size_t size) {
    if (!d->req->srcBytes) return L"";
    double pct = 100.0 * (1.0 - (double)size / (double)d->req->srcBytes);
    wchar_t b[64];
    if (pct >= 0) swprintf(b, 64, T(L"원본 대비 %.0f%% 감소"), pct);
    else swprintf(b, 64, T(L"원본보다 %.0f%% 커짐"), -pct);
    return b;
}

void StartTable(Dlg* d) {
    d->rows.clear();
    std::vector<int> params;
    if (d->kind == K_JPG) params.assign(std::begin(kJpgSteps), std::end(kJpgSteps));
    else if (d->kind == K_PNG8) params.assign(std::begin(kPngSteps), std::end(kPngSteps));
    else params.push_back(0);
    for (int p : params) { Row r; r.param = p; d->rows.push_back(r); }
    {
        std::lock_guard<std::mutex> lk(d->sh.m);
        d->sh.tableGen = ++d->gen;
        d->sh.tableKind = d->kind;
        d->sh.tableParams = params;
        d->sh.tableNext = 0;
    }
    d->sh.cv.notify_one();
    HWND lb = GetDlgItem(d->hwnd, IDC_TABLE);
    SendMessageW(lb, LB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < d->rows.size(); ++i) SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)L"");
}

void RequestCurrent(Dlg* d) {
    bool pv = IsDlgButtonChecked(d->hwnd, IDC_PREVIEW) == BST_CHECKED;
    {
        std::lock_guard<std::mutex> lk(d->sh.m);
        d->sh.curPending = true;
        d->sh.curGen = ++d->gen;
        d->sh.curKind = d->kind;
        d->sh.curParam = CurParam(d);
        d->sh.curPreview = pv;
    }
    d->sh.cv.notify_one();
    SetDlgItemTextW(d->hwnd, IDC_RESULT2, T(L"계산 중…"));
    if (!pv && d->req->setPreview) d->req->setPreview(nullptr, L"");
}

void UpdateSliderUi(Dlg* d) {
    HWND sl = GetDlgItem(d->hwnd, IDC_SLIDER);
    wchar_t b[32];
    if (d->kind == K_JPG) {
        SendMessageW(sl, TBM_SETRANGE, TRUE, MAKELPARAM(1, 100));
        SendMessageW(sl, TBM_SETPOS, TRUE, d->jpgQ);
        SetDlgItemTextW(d->hwnd, IDC_VALUELBL, T(L"품질"));
        swprintf(b, 32, L"%d", d->jpgQ);
        EnableWindow(sl, TRUE);
    } else if (d->kind == K_PNG8) {
        SendMessageW(sl, TBM_SETRANGE, TRUE, MAKELPARAM(2, 256));
        SendMessageW(sl, TBM_SETPOS, TRUE, d->pngColors);
        SetDlgItemTextW(d->hwnd, IDC_VALUELBL, T(L"색상 수"));
        swprintf(b, 32, T(L"%d색"), d->pngColors);
        EnableWindow(sl, TRUE);
    } else {
        SetDlgItemTextW(d->hwnd, IDC_VALUELBL, T(L"압축"));
        swprintf(b, 32, T(L"무손실"));
        EnableWindow(sl, FALSE);
    }
    SetDlgItemTextW(d->hwnd, IDC_VALUE, b);
    InvalidateRect(GetDlgItem(d->hwnd, IDC_TABLE), nullptr, TRUE);
}

void DrawRow(Dlg* d, DRAWITEMSTRUCT* di) {
    if (di->itemID == (UINT)-1 || di->itemID >= d->rows.size()) return;
    const Row& r = d->rows[di->itemID];
    HDC dc = di->hDC;
    RECT rc = di->rcItem;
    bool current = r.param == CurParam(d);
    bool sel = (di->itemState & ODS_SELECTED) != 0;
    COLORREF bg = current ? RGB(232, 236, 255) : (sel ? RGB(242, 242, 246) : RGB(255, 255, 255));
    HBRUSH hb = CreateSolidBrush(bg);
    FillRect(dc, &rc, hb);
    DeleteObject(hb);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, current ? d->bold : d->font);
    SetTextColor(dc, RGB(30, 30, 40));
    RECT t = rc;
    t.left += d->S(10);
    t.right = t.left + d->S(92);
    std::wstring label = ParamText(d->kind, r.param);
    DrawTextW(dc, label.c_str(), -1, &t, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    // bar
    size_t maxSize = d->req->srcBytes;
    for (auto& x : d->rows) if (x.done && x.ok) maxSize = std::max(maxSize, x.size);
    RECT bar = rc;
    bar.left = rc.left + d->S(106);
    bar.right = rc.right - d->S(170);
    bar.top += d->S(7);
    bar.bottom -= d->S(7);
    HBRUSH track = CreateSolidBrush(RGB(232, 232, 238));
    FillRect(dc, &bar, track);
    DeleteObject(track);
    if (r.done && r.ok && maxSize) {
        RECT f = bar;
        f.right = f.left + (LONG)((bar.right - bar.left) * std::min(1.0, (double)r.size / maxSize));
        HBRUSH fill = CreateSolidBrush(current ? RGB(79, 107, 255) : RGB(140, 156, 240));
        FillRect(dc, &f, fill);
        DeleteObject(fill);
    }
    RECT sz = rc;
    sz.left = rc.right - d->S(162);
    sz.right = rc.right - d->S(8);
    std::wstring txt;
    if (!r.done) txt = T(L"계산 중…");
    else if (!r.ok) txt = T(L"실패");
    else {
        txt = FormatBytes(r.size);
        if (d->req->srcBytes) {
            wchar_t b[32];
            double pct = 100.0 * ((double)r.size / d->req->srcBytes - 1.0);
            swprintf(b, 32, L"  (%+.0f%%)", pct);
            txt += b;
        }
    }
    SetTextColor(dc, r.done ? RGB(30, 30, 40) : RGB(140, 140, 150));
    DrawTextW(dc, txt.c_str(), -1, &sz, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
    SelectObject(dc, of);
}

std::wstring DefaultSaveName(Dlg* d) {
    std::wstring name = PathFindFileNameW(d->req->srcPath.c_str());
    size_t k = name.find_last_of(L'.');
    if (k != std::wstring::npos) name = name.substr(0, k);
    wchar_t suf[48];
    if (d->kind == K_JPG) swprintf(suf, 48, L"_q%d.jpg", d->jpgQ);
    else if (d->kind == K_PNG8) swprintf(suf, 48, L"_%dc.png", d->pngColors);
    else swprintf(suf, 48, L"_opt.png");
    return name + suf;
}

bool DoSave(Dlg* d) {
    std::vector<BYTE> bytes;
    if (d->last && d->last->ok && d->last->kind == d->kind && d->last->param == CurParam(d)) {
        bytes = d->last->bytes;
    } else {
        HCURSOR oc = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        bool ok = Encode(*d->req->pixels, d->kind, CurParam(d), bytes);
        SetCursor(oc);
        if (!ok) { MessageBoxW(d->hwnd, T(L"압축하지 못했습니다."), APP_NAME, MB_ICONERROR); return false; }
    }
    bool jpg = d->kind == K_JPG;
    auto mkFilter = [](const wchar_t* a, const wchar_t* b) {
        std::wstring f = a; f += L'\0'; f += b; f += L'\0'; f += L'\0';
        return f;
    };
    std::wstring filter = jpg ? mkFilter(T(L"JPEG 이미지 (*.jpg)"), L"*.jpg;*.jpeg") : mkFilter(T(L"PNG 이미지 (*.png)"), L"*.png");
    std::vector<wchar_t> buf(4096, 0);
    std::wstring def = DefaultSaveName(d);
    wcsncpy(buf.data(), def.c_str(), buf.size() - 1);
    std::wstring dir = d->req->srcPath;
    size_t k = dir.find_last_of(L"\\/");
    dir = k == std::wstring::npos ? L"" : dir.substr(0, k);
    OPENFILENAMEW ofn = {sizeof(ofn)};
    ofn.hwndOwner = d->hwnd;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = (DWORD)buf.size();
    ofn.lpstrInitialDir = dir.empty() ? nullptr : dir.c_str();
    ofn.lpstrTitle = T(L"압축한 이미지 저장 (크기 그대로)");
    ofn.lpstrDefExt = jpg ? L"jpg" : L"png";
    ofn.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOREADONLYRETURN;
    if (!GetSaveFileNameW(&ofn)) return false;
    std::wstring out = buf.data();
    std::wstring tmp = out + L".svtmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    bool ok = h != INVALID_HANDLE_VALUE;
    if (ok) {
        DWORD wr = 0;
        ok = WriteFile(h, bytes.data(), (DWORD)bytes.size(), &wr, nullptr) && wr == bytes.size();
        CloseHandle(h);
    }
    if (ok) ok = MoveFileExW(tmp.c_str(), out.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) != 0;
    if (!ok) {
        DeleteFileW(tmp.c_str());
        MessageBoxW(d->hwnd, T(L"파일을 저장하지 못했습니다. (다른 프로그램에서 사용 중인지 확인하세요)"), APP_NAME, MB_ICONERROR);
        return false;
    }
    d->req->savedPath = out;
    d->req->savedBytes = bytes.size();
    if (jpg) d->req->jpegQuality = d->jpgQ;
    return true;
}

LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Dlg* d = (Dlg*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            auto cs = (CREATESTRUCTW*)lp;
            d = (Dlg*)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)d);
            d->hwnd = hwnd;
            d->dpi = DpiOf(hwnd);
            d->font = CreateFontW(-MulDiv(9, d->dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Malgun Gothic");
            d->bold = CreateFontW(-MulDiv(9, d->dpi, 72), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Malgun Gothic");
            d->big = CreateFontW(-MulDiv(14, d->dpi, 72), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Malgun Gothic");
            HINSTANCE hi = cs->hInstance;
            auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, HFONT f, DWORD ex = 0) {
                HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, d->S(x), d->S(y), d->S(w), d->S(h), hwnd, (HMENU)(INT_PTR)id, hi, nullptr);
                SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
                return c;
            };
            const Pixels& px = *d->req->pixels;
            wchar_t info[600];
            std::wstring nm = PathFindFileNameW(d->req->srcPath.c_str());
            if (nm.size() > 48) nm = nm.substr(0, 46) + L"…";
            swprintf(info, 600, T(L"원본: %ls\n%d × %d px  ·  %ls  ·  %ls   (픽셀 크기는 그대로 유지)"), nm.c_str(), px.w, px.h,
                     FormatBytes(d->req->srcBytes).c_str(), d->req->srcFmt.c_str());
            mk(L"STATIC", info, SS_LEFT, 16, 12, 420, 36, IDC_INFO, d->font);
            mk(L"STATIC", T(L"압축 방식"), SS_LEFT, 16, 60, 84, 20, -1, d->bold);
            HWND cb = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 104, 56, 332, 200, IDC_KIND, d->font);
            SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)T(L"JPG — 품질 조절 (사진에 추천)"));
            SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)T(L"PNG 8비트 — 색상 수 조절 (투명 유지)"));
            SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)T(L"PNG — 무손실 최적화 (화질 변화 없음)"));
            SendMessageW(cb, CB_SETCURSEL, d->kind, 0);
            mk(L"STATIC", T(L"품질"), SS_LEFT, 16, 98, 84, 20, IDC_VALUELBL, d->bold);
            mk(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 98, 92, 270, 30, IDC_SLIDER, d->font);
            mk(L"STATIC", L"", SS_RIGHT, 372, 98, 64, 20, IDC_VALUE, d->bold);
            mk(L"STATIC", T(L"예상 용량: 계산 중…"), SS_LEFT, 16, 132, 420, 30, IDC_RESULT, d->big);
            mk(L"STATIC", L"", SS_LEFT, 16, 164, 420, 20, IDC_RESULT2, d->font);
            HWND pv = mk(L"BUTTON", T(L"이미지 창에서 압축된 화질 미리보기"), BS_AUTOCHECKBOX | WS_TABSTOP, 16, 190, 420, 22, IDC_PREVIEW, d->font);
            SendMessageW(pv, BM_SETCHECK, BST_CHECKED, 0);
            mk(L"STATIC", T(L"단계별 예상 용량  (클릭하면 해당 값 적용)"), SS_LEFT, 16, 222, 420, 20, IDC_TABLELBL, d->bold);
            mk(L"LISTBOX", L"", LBS_OWNERDRAWFIXED | LBS_NOTIFY | WS_VSCROLL | WS_TABSTOP | LBS_NOINTEGRALHEIGHT, 16, 244, 420, 200, IDC_TABLE, d->font, WS_EX_CLIENTEDGE);
            mk(L"BUTTON", T(L"저장…"), BS_DEFPUSHBUTTON | WS_TABSTOP, 248, 456, 90, 30, IDOK, d->font);
            mk(L"BUTTON", T(L"닫기"), BS_PUSHBUTTON | WS_TABSTOP, 346, 456, 90, 30, IDCANCEL, d->font);
            UpdateSliderUi(d);
            StartTable(d);
            RequestCurrent(d);
            return 0;
        }
        case WM_MEASUREITEM: {
            auto mi = (MEASUREITEMSTRUCT*)lp;
            int dpi = d ? d->dpi : DpiOf(hwnd);
            mi->itemHeight = MulDiv(26, dpi, 96);
            return TRUE;
        }
        case WM_DRAWITEM:
            if (d && wp == IDC_TABLE) { DrawRow(d, (DRAWITEMSTRUCT*)lp); return TRUE; }
            break;
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)wp;
            SetBkMode(dc, TRANSPARENT);
            if (d && (HWND)lp == GetDlgItem(hwnd, IDC_RESULT)) SetTextColor(dc, RGB(52, 76, 220));
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        case WM_HSCROLL:
            if (d && (HWND)lp == GetDlgItem(hwnd, IDC_SLIDER)) {
                int pos = (int)SendMessageW((HWND)lp, TBM_GETPOS, 0, 0);
                if (d->kind == K_JPG) d->jpgQ = pos;
                else if (d->kind == K_PNG8) d->pngColors = pos;
                wchar_t b[32];
                if (d->kind == K_JPG) swprintf(b, 32, L"%d", pos);
                else swprintf(b, 32, T(L"%d색"), pos);
                SetDlgItemTextW(hwnd, IDC_VALUE, b);
                InvalidateRect(GetDlgItem(hwnd, IDC_TABLE), nullptr, TRUE);
                SetTimer(hwnd, TIMER_DEBOUNCE, 160, nullptr);
                return 0;
            }
            break;
        case WM_TIMER:
            if (d && wp == TIMER_DEBOUNCE) { KillTimer(hwnd, TIMER_DEBOUNCE); RequestCurrent(d); return 0; }
            break;
        case WM_CMP_TABLE: {
            std::unique_ptr<Result> r((Result*)lp);
            if (!d || r->gen != d->sh.tableGen || wp >= d->rows.size()) return 0;
            Row& row = d->rows[wp];
            row.done = true;
            row.ok = r->ok;
            row.size = r->size;
            InvalidateRect(GetDlgItem(hwnd, IDC_TABLE), nullptr, TRUE);
            return 0;
        }
        case WM_CMP_CURRENT: {
            std::unique_ptr<Result> r((Result*)lp);
            if (!d || r->gen != d->gen) return 0;  // stale
            if (!r->ok) {
                SetDlgItemTextW(hwnd, IDC_RESULT, T(L"예상 용량: 압축 실패"));
                SetDlgItemTextW(hwnd, IDC_RESULT2, L"");
                return 0;
            }
            std::wstring t = T(L"예상 용량: ") + FormatBytes(r->size);
            SetDlgItemTextW(hwnd, IDC_RESULT, t.c_str());
            std::wstring sub = Reduction(d, r->size);
            if (!sub.empty()) sub = T(L"원본 ") + FormatBytes(d->req->srcBytes) + L"  →  " + sub;
            SetDlgItemTextW(hwnd, IDC_RESULT2, sub.c_str());
            if (IsDlgButtonChecked(hwnd, IDC_PREVIEW) == BST_CHECKED && !r->preview.empty() && d->req->setPreview)
                d->req->setPreview(&r->preview, T(L"미리보기 · ") + ParamText(r->kind, r->param) + L" · " + FormatBytes(r->size));
            r->preview = Pixels();
            d->last = std::move(r);
            return 0;
        }
        case WM_COMMAND: {
            if (!d) break;
            int id = LOWORD(wp), code = HIWORD(wp);
            if (id == IDC_KIND && code == CBN_SELCHANGE) {
                d->kind = (int)SendDlgItemMessageW(hwnd, IDC_KIND, CB_GETCURSEL, 0, 0);
                UpdateSliderUi(d);
                StartTable(d);
                RequestCurrent(d);
                return 0;
            }
            if (id == IDC_PREVIEW && code == BN_CLICKED) { RequestCurrent(d); return 0; }
            if (id == IDC_TABLE && (code == LBN_SELCHANGE || code == LBN_DBLCLK)) {
                int sel = (int)SendDlgItemMessageW(hwnd, IDC_TABLE, LB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel < (int)d->rows.size() && d->kind != K_PNG) {
                    if (d->kind == K_JPG) d->jpgQ = d->rows[sel].param;
                    else d->pngColors = d->rows[sel].param;
                    UpdateSliderUi(d);
                    RequestCurrent(d);
                }
                return 0;
            }
            if (id == IDOK) {
                if (DoSave(d)) { d->accepted = true; d->done = true; }
                return 0;
            }
            if (id == IDCANCEL) { d->done = true; return 0; }
            break;
        }
        case WM_CLOSE:
            if (d) d->done = true;
            return 0;
        case WM_DESTROY:
            if (d) d->done = true;  // e.g. owner image closed from the tray
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

bool ShowCompressDialog(CompressRequest& req) {
    if (!req.pixels || req.pixels->empty()) return false;
    static bool registered = false;
    HINSTANCE hi = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc = {sizeof(wc)};
        wc.lpfnWndProc = Proc;
        wc.hInstance = hi;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
        wc.lpszClassName = L"SmartViewerCompressDlg";
        wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
        RegisterClassExW(&wc);
        registered = true;
    }
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    auto d = std::make_unique<Dlg>();
    d->req = &req;
    // pick a sensible start: PNG8 for images with transparency, JPG otherwise
    bool hasAlpha = false;
    for (uint32_t p : req.pixels->px) if ((p >> 24) != 255) { hasAlpha = true; break; }
    d->kind = hasAlpha ? K_PNG8 : K_JPG;
    d->jpgQ = std::max(1, std::min(100, req.jpegQuality));
    d->sh.img = std::make_shared<Pixels>(*req.pixels);

    int dpi = DpiOf(req.owner);
    RECT rc = {0, 0, MulDiv(452, dpi, 96), MulDiv(500, dpi, 96)};
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    DWORD ex = WS_EX_DLGMODALFRAME | WS_EX_TOPMOST;
    AdjustWindowRectEx(&rc, style, FALSE, ex);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    // place beside the image window so the live preview stays visible
    RECT ow = {};
    GetWindowRect(req.owner, &ow);
    MONITORINFO mi = {sizeof(mi)};
    GetMonitorInfoW(MonitorFromWindow(req.owner, MONITOR_DEFAULTTONEAREST), &mi);
    RECT wa = mi.rcWork;
    int x, y;
    if (ow.right + 12 + w <= wa.right) x = ow.right + 12;
    else if (ow.left - 12 - w >= wa.left) x = ow.left - 12 - w;
    else x = wa.right - w - 16;
    y = std::max((int)wa.top + 16, std::min((int)ow.top, (int)(wa.bottom - h - 16)));

    HWND dlg = CreateWindowExW(ex, L"SmartViewerCompressDlg", T(L"용량 줄이기 — 압축률 조절 (크기 그대로)"), style, x, y, w, h,
                               req.owner, nullptr, hi, d.get());
    if (!dlg) return false;
    d->sh.dlg = dlg;
    d->worker = std::thread(WorkerMain, &d->sh);
    if (req.owner) EnableWindow(req.owner, FALSE);
    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
    MSG msg;
    bool quit = false;
    while (!d->done) {
        BOOL r = GetMessageW(&msg, nullptr, 0, 0);
        if (r <= 0) { quit = true; break; }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { d->done = true; continue; }
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    {
        std::lock_guard<std::mutex> lk(d->sh.m);
        d->sh.quit = true;
    }
    d->sh.cv.notify_all();
    if (d->worker.joinable()) d->worker.join();
    // drop results the worker posted after we stopped listening
    while (PeekMessageW(&msg, dlg, WM_CMP_TABLE, WM_CMP_CURRENT, PM_REMOVE)) delete (Result*)msg.lParam;
    if (req.setPreview) req.setPreview(nullptr, L"");
    if (req.owner) EnableWindow(req.owner, TRUE);
    SetWindowLongPtrW(dlg, GWLP_USERDATA, 0);
    DestroyWindow(dlg);
    if (d->font) DeleteObject(d->font);
    if (d->bold) DeleteObject(d->bold);
    if (d->big) DeleteObject(d->big);
    if (req.owner) SetForegroundWindow(req.owner);
    if (quit) PostQuitMessage(0);
    return d->accepted;
}
