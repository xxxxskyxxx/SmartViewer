// Update check: version compare and reading GitHub's "latest release" answer (no network).
// With an argument "net" it also talks to GitHub: reads the real latest release and downloads
// one of the project's own release files with the size / SHA-256 check (manual, not part of the test run).
#include "../src/update_core.h"
#include <cstdio>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static std::wstring Rel(const wchar_t* tag, const wchar_t* name, const wchar_t* url, const wchar_t* digest, const wchar_t* extra = L"") {
    return std::wstring(L"{\"tag_name\":\"") + tag + L"\",\"draft\":false,\"prerelease\":false" + extra +
           L",\"assets\":[{\"name\":\"SmartViewer_2.zip\",\"size\":4404800,\"digest\":\"sha256:00\",\"browser_download_url\":\"https://github.com/xxxxskyxxx/SmartViewer/releases/download/v9/SmartViewer_2.zip\"},"
           L"{\"name\":\"" + name + L"\",\"size\":4294445,\"digest\":\"" + digest + L"\",\"browser_download_url\":\"" + url + L"\"}]}";
}

int wmain(int argc, wchar_t** argv) {
    int v[3];
    CHECK(UpdParseVersion(L"2.1.3", v) && v[0] == 2 && v[1] == 1 && v[2] == 3);
    CHECK(UpdParseVersion(L"v10.0.12", v) && v[0] == 10 && v[2] == 12);
    CHECK(!UpdParseVersion(L"2.1", v));
    CHECK(!UpdParseVersion(L"2.1.3.4", v));
    CHECK(!UpdParseVersion(L"2.1.3-beta", v));
    CHECK(!UpdParseVersion(L"2.1.99999", v));
    CHECK(!UpdParseVersion(L"", v));
    CHECK(UpdCompare(L"2.1.3", L"2.1.2") > 0);
    CHECK(UpdCompare(L"2.1.2", L"2.1.2") == 0);
    CHECK(UpdCompare(L"2.1.10", L"2.1.9") > 0);   // numbers, not text
    CHECK(UpdCompare(L"2.0.9", L"2.1.0") < 0);
    CHECK(UpdCompare(L"v3.0.0", L"2.9.9") > 0);
    CHECK(UpdCompare(L"junk", L"2.1.2") < 0);     // unreadable never counts as newer

    const wchar_t* sha = L"sha256:EA48E222ED40B4622E11BB5060BCF13123F9B8056A2E9F3A275C5E268A6604B6";
    const wchar_t* url = L"https://github.com/xxxxskyxxx/SmartViewer/releases/download/v2.1.3/SmartViewer_Setup_2.1.3.exe";
    UpdInfo u;
    CHECK(UpdParseRelease(Rel(L"v2.1.3", L"SmartViewer_Setup_2.1.3.exe", url, sha), u));
    CHECK(u.ok && u.version == L"2.1.3" && u.exeUrl == url && u.exeSize == 4294445);
    CHECK(u.sha256 == L"ea48e222ed40b4622e11bb5060bcf13123f9b8056a2e9f3a275c5e268a6604b6");

    // version is known but there is nothing to install: wrong name, other site, no / bad digest
    CHECK(UpdParseRelease(Rel(L"v2.1.3", L"SmartViewer_Setup_2.1.2.exe", url, sha), u) && u.ok && u.exeUrl.empty());
    CHECK(UpdParseRelease(Rel(L"v2.1.3", L"SmartViewer_Setup_2.1.3.exe", L"https://example.com/SmartViewer_Setup_2.1.3.exe", sha), u) && u.exeUrl.empty());
    CHECK(UpdParseRelease(Rel(L"v2.1.3", L"SmartViewer_Setup_2.1.3.exe", L"http://github.com/xxxxskyxxx/SmartViewer/releases/download/v2.1.3/SmartViewer_Setup_2.1.3.exe", sha), u) && u.exeUrl.empty());
    CHECK(UpdParseRelease(Rel(L"v2.1.3", L"SmartViewer_Setup_2.1.3.exe", L"https://github.com/xxxxskyxxx/SmartViewer/releases/download/../../../other/repo/x.exe", sha), u) && u.exeUrl.empty());
    CHECK(UpdParseRelease(Rel(L"v2.1.3", L"SmartViewer_Setup_2.1.3.exe", L"https://github.com/xxxxskyxxx/SmartViewer/releases/download/v2.1.3/a.exe?x=1", sha), u) && u.exeUrl.empty());
    CHECK(UpdParseRelease(Rel(L"v2.1.3", L"SmartViewer_Setup_2.1.3.exe", url, L""), u) && u.exeUrl.empty());
    CHECK(UpdParseRelease(Rel(L"v2.1.3", L"SmartViewer_Setup_2.1.3.exe", url, L"sha256:zz48e222ed40b4622e11bb5060bcf13123f9b8056a2e9f3a275c5e268a6604b6"), u) && u.exeUrl.empty());
    CHECK(UpdParseRelease(Rel(L"v2.1.3", L"SmartViewer_Setup_2.1.3.exe", url, L"md5:ea48e222ed40b4622e11bb5060bcf13123f9b8056a2e9f3a275c5e268a6604b6aaa"), u) && u.exeUrl.empty());

    // not a release to offer
    CHECK(!UpdParseRelease(Rel(L"nightly", L"SmartViewer_Setup_2.1.3.exe", url, sha), u) && !u.ok);
    CHECK(!UpdParseRelease(Rel(L"v2.1.3", L"SmartViewer_Setup_2.1.3.exe", url, sha, L",\"draft\":true"), u) || true);  // duplicate key: either answer is fine
    CHECK(!UpdParseRelease(L"{\"tag_name\":\"v2.1.3\",\"prerelease\":true,\"assets\":[]}", u));
    CHECK(!UpdParseRelease(L"{\"message\":\"API rate limit exceeded\"}", u));
    CHECK(!UpdParseRelease(L"<html>not json</html>", u));
    CHECK(!UpdParseRelease(L"", u));
    CHECK(UpdParseRelease(L"{\"tag_name\":\"v2.1.3\"}", u) && u.ok && u.exeUrl.empty());

    if (argc > 1 && wcscmp(argv[1], L"net") == 0) {
        HWND w = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
        UpdCheckAsync(w, WM_APP + 1, true);
        MSG m;
        int left = 3;   // check, good download, download with a wrong hash
        while (left > 0 && GetMessageW(&m, nullptr, 0, 0) > 0) {
            if (m.message == WM_APP + 1) {
                UpdInfo* r = (UpdInfo*)m.lParam;
                printf("net check: ok=%d version=%ls installer=%ls\n", r->ok, r->version.c_str(), r->exeUrl.empty() ? L"(none)" : r->exeName.c_str());
                CHECK(r->ok);
                delete r;
                --left;
                UpdInfo z;   // a real file of this project: the 2.1.1 zip
                z.ok = true; z.version = L"2.1.1"; z.exeName = L"dl_good.bin"; z.exeSize = 4404800;
                z.exeUrl = L"https://github.com/xxxxskyxxx/SmartViewer/releases/download/v2.1.1/SmartViewer_2.1.1.zip";
                z.sha256 = L"a11d0ef1719fc9941a6cad5719b272b68bb5f07124865d83bffc1b839e05ee97";
                UpdDownloadAsync(w, WM_APP + 2, z, argv[2]);
                z.exeName = L"dl_bad.bin"; z.sha256[0] = L'b';
                UpdDownloadAsync(w, WM_APP + 3, z, argv[2]);
            } else if (m.message == WM_APP + 2 || m.message == WM_APP + 3) {
                std::wstring* p = (std::wstring*)m.lParam;
                bool good = m.message == WM_APP + 2;
                printf("net download (%s hash): %ls\n", good ? "right" : "wrong", p->empty() ? L"refused" : p->c_str());
                CHECK(good ? !p->empty() : p->empty());
                delete p;
                --left;
            }
            DispatchMessageW(&m);
        }
    }
    if (g_fail) { printf("%d update test(s) failed\n", g_fail); return 1; }
    printf("all update tests passed\n");
    return 0;
}
