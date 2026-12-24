// Update check: the parts that do not touch the network (version compare, reading the GitHub
// "latest release" JSON). Kept apart so tests/test_update.cpp can run them.
#pragma once
#include "common.h"

#define UPD_HOST      L"api.github.com"
#define UPD_API_PATH  L"/repos/xxxxskyxxx/SmartViewer/releases/latest"
#define UPD_PAGE_URL  L"https://github.com/xxxxskyxxx/SmartViewer/releases/latest"
// An installer is only ever downloaded from below this address.
#define UPD_DL_PREFIX L"https://github.com/xxxxskyxxx/SmartViewer/releases/download/"

struct UpdInfo {
    bool ok = false;            // the release information was read
    std::wstring version;       // "2.1.3" (no leading v)
    std::wstring exeUrl;        // empty: no installer that can be verified -> open the release page instead
    std::wstring exeName;
    std::wstring sha256;        // 64 lowercase hex digits
    unsigned long long exeSize = 0;
};

// "2.1.3" or "v2.1.3" -> {2,1,3}. Exactly three numbers, nothing else.
inline bool UpdParseVersion(const std::wstring& s, int v[3]) {
    size_t i = (!s.empty() && (s[0] == L'v' || s[0] == L'V')) ? 1 : 0;
    for (int k = 0; k < 3; ++k) {
        if (i >= s.size() || s[i] < L'0' || s[i] > L'9') return false;
        long n = 0;
        size_t digits = 0;
        while (i < s.size() && s[i] >= L'0' && s[i] <= L'9') {
            n = n * 10 + (s[i] - L'0');
            if (++digits > 4) return false;
            ++i;
        }
        v[k] = (int)n;
        if (k < 2) { if (i >= s.size() || s[i] != L'.') return false; ++i; }
    }
    return i == s.size();
}

// <0: a is older than b, 0: same, >0: newer. Text that is not a version counts as 0.0.0.
inline int UpdCompare(const std::wstring& a, const std::wstring& b) {
    int x[3] = {0, 0, 0}, y[3] = {0, 0, 0};
    if (!UpdParseVersion(a, x)) x[0] = x[1] = x[2] = 0;
    if (!UpdParseVersion(b, y)) y[0] = y[1] = y[2] = 0;
    for (int k = 0; k < 3; ++k) if (x[k] != y[k]) return x[k] < y[k] ? -1 : 1;
    return 0;
}

// Reads the body of GET /repos/.../releases/latest. The installer is accepted only when its name is
// exactly SmartViewer_Setup_<version>.exe, its address is under UPD_DL_PREFIX, and GitHub gives a SHA-256 for it.
inline bool UpdParseRelease(const std::wstring& json, UpdInfo& out) {
    out = UpdInfo();
    JVal root;
    if (!JParse(json, root) || root.t != JVal::Obj) return false;
    if (root.boolean(L"draft", false) || root.boolean(L"prerelease", false)) return false;
    int v[3];
    std::wstring tag = root.str(L"tag_name");
    if (!UpdParseVersion(tag, v)) return false;
    out.version = std::to_wstring(v[0]) + L"." + std::to_wstring(v[1]) + L"." + std::to_wstring(v[2]);
    out.ok = true;
    const JVal* assets = root.get(L"assets");
    if (!assets || assets->t != JVal::Arr) return true;
    const std::wstring want = L"SmartViewer_Setup_" + out.version + L".exe";
    const std::wstring prefix = UPD_DL_PREFIX;
    for (const JVal& a : assets->a) {
        if (a.t != JVal::Obj || a.str(L"name") != want) continue;
        std::wstring url = a.str(L"browser_download_url"), dig = a.str(L"digest");
        double size = a.num(L"size", 0);
        if (url.compare(0, prefix.size(), prefix) != 0) continue;
        if (url.find_first_of(L"?#\\ \t\r\n\"'<>") != std::wstring::npos || url.find(L"..") != std::wstring::npos) continue;
        if (dig.size() != 7 + 64 || dig.compare(0, 7, L"sha256:") != 0) continue;
        std::wstring hex = dig.substr(7);
        bool good = true;
        for (wchar_t& c : hex) {
            if (c >= L'A' && c <= L'F') c = (wchar_t)(c - L'A' + L'a');
            if (!((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f'))) good = false;
        }
        if (!good || size < 100000 || size > 200e6) continue;
        out.exeUrl = url;
        out.exeName = want;
        out.sha256 = hex;
        out.exeSize = (unsigned long long)size;
        break;
    }
    return true;
}

// ---------------- update.cpp ----------------
// Both run on their own thread and answer with PostMessage(notify, msg, ...):
//   check:    wParam = 1 when the user asked for it, lParam = new UpdInfo (the receiver deletes it)
//   download: lParam = new std::wstring, the checked installer's path or empty on failure (the receiver deletes it)
void UpdCheckAsync(HWND notify, UINT msg, bool manual);
void UpdDownloadAsync(HWND notify, UINT msg, UpdInfo info, std::wstring dir);
