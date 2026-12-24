// Update check and installer download (WinHTTP, HTTPS only).
// The only addresses used are api.github.com (release information) and the project's own
// release downloads on github.com. Nothing about the user or the opened files is sent.
#include "update_core.h"
#include <winhttp.h>
#include <wincrypt.h>
#include <thread>

namespace {

struct Handle {
    HINTERNET h = nullptr;
    ~Handle() { if (h) WinHttpCloseHandle(h); }
};

// GET an https address. Either collects the body in memory (file == INVALID_HANDLE_VALUE) or writes it to file.
// Stops with an error when the body is longer than cap.
bool HttpsGet(const std::wstring& url, bool json, std::string* body, HANDLE file, unsigned long long cap, unsigned long long* total) {
    URL_COMPONENTS uc = {sizeof(uc)};
    wchar_t host[256] = {}, path[2048] = {};
    uc.lpszHostName = host; uc.dwHostNameLength = 255;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 2047;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) return false;
    Handle ses, con, req;
    ses.h = WinHttpOpen(L"SmartViewer/" APP_VERSION, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses.h) ses.h = WinHttpOpen(L"SmartViewer/" APP_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses.h) return false;
    WinHttpSetTimeouts(ses.h, 8000, 8000, 15000, 30000);
    // redirects (GitHub sends downloads to its file servers) may only go from https to https
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    WinHttpSetOption(ses.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect));
    con.h = WinHttpConnect(ses.h, host, uc.nPort, 0);
    if (!con.h) return false;
    req.h = WinHttpOpenRequest(con.h, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!req.h) return false;
    const wchar_t* headers = json ? L"Accept: application/vnd.github+json\r\n" : L"Accept: application/octet-stream\r\n";
    if (!WinHttpSendRequest(req.h, headers, (DWORD)-1, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) return false;
    if (!WinHttpReceiveResponse(req.h, nullptr)) return false;
    DWORD status = 0, len = sizeof(status);
    if (!WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &len, WINHTTP_NO_HEADER_INDEX) || status != 200)
        return false;
    unsigned long long got = 0;
    std::vector<char> buf(64 * 1024);
    for (;;) {
        DWORD n = 0;
        if (!WinHttpReadData(req.h, buf.data(), (DWORD)buf.size(), &n)) return false;
        if (!n) break;
        got += n;
        if (got > cap) return false;
        if (file != INVALID_HANDLE_VALUE) {
            DWORD w = 0;
            if (!WriteFile(file, buf.data(), n, &w, nullptr) || w != n) return false;
        } else if (body) body->append(buf.data(), n);
    }
    if (total) *total = got;
    return true;
}

bool Sha256OfFile(HANDLE f, std::wstring& hex) {
    HCRYPTPROV prov = 0;
    HCRYPTHASH hash = 0;
    bool ok = false;
    if (!CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return false;
    if (CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hash)) {
        std::vector<BYTE> buf(64 * 1024);
        DWORD n = 0;
        ok = SetFilePointer(f, 0, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER;
        while (ok && ReadFile(f, buf.data(), (DWORD)buf.size(), &n, nullptr) && n) ok = CryptHashData(hash, buf.data(), n, 0) != FALSE;
        BYTE dig[32];
        DWORD dl = 32;
        if (ok && CryptGetHashParam(hash, HP_HASHVAL, dig, &dl, 0) && dl == 32) {
            static const wchar_t* k = L"0123456789abcdef";
            hex.clear();
            for (BYTE b : dig) { hex += k[b >> 4]; hex += k[b & 15]; }
        } else ok = false;
        CryptDestroyHash(hash);
    }
    CryptReleaseContext(prov, 0);
    return ok;
}

}  // namespace

void UpdCheckAsync(HWND notify, UINT msg, bool manual) {
    std::thread([notify, msg, manual]() {
        UpdInfo* info = new UpdInfo();
        std::string body;
        if (HttpsGet(std::wstring(L"https://") + UPD_HOST + UPD_API_PATH, true, &body, INVALID_HANDLE_VALUE, 2 * 1024 * 1024, nullptr)) {
            int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, body.data(), (int)body.size(), nullptr, 0);
            std::wstring text(n > 0 ? n : 0, 0);
            if (n > 0) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, body.data(), (int)body.size(), &text[0], n);
            if (n > 0) UpdParseRelease(text, *info);
        }
        if (!PostMessageW(notify, msg, manual ? 1 : 0, (LPARAM)info)) delete info;
    }).detach();
}

// Downloads the installer into dir, checks its size and SHA-256, and only then gives it its .exe name.
// The file stays open (no writing by others) from the download until after the check.
void UpdDownloadAsync(HWND notify, UINT msg, UpdInfo info, std::wstring dir) {
    std::thread([notify, msg, info, dir]() {
        std::wstring* result = new std::wstring();   // empty = failed
        const std::wstring prefix = UPD_DL_PREFIX;
        if (!info.exeUrl.empty() && info.exeUrl.compare(0, prefix.size(), prefix) == 0 && info.sha256.size() == 64) {
            CreateDirectoryW(dir.c_str(), nullptr);
            std::wstring part = dir + L"\\" + info.exeName + L".part", fin = dir + L"\\" + info.exeName;
            DeleteFileW(fin.c_str());
            HANDLE f = CreateFileW(part.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (f != INVALID_HANDLE_VALUE) {
                unsigned long long got = 0;
                std::wstring hex;
                bool ok = HttpsGet(info.exeUrl, false, nullptr, f, info.exeSize, &got) && got == info.exeSize;
                ok = ok && FlushFileBuffers(f) && Sha256OfFile(f, hex) && hex == info.sha256;
                ok = ok && MoveFileExW(part.c_str(), fin.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
                CloseHandle(f);
                if (ok) *result = fin;
                else DeleteFileW(part.c_str());
            }
        }
        if (!PostMessageW(notify, msg, 0, (LPARAM)result)) delete result;
    }).detach();
}
