// Smart Viewer - subtitles for videos: load (.smi / .srt / .vtt / .ass / .ssa), find next to the video, look up by time
#include "common.h"
#include "subtitle_core.h"

struct SubTrack {
    std::vector<subs::Cue> cues;
    std::wstring path;
    double offset = 0;  // seconds added to the cue times (sync adjustment)
};

static const wchar_t* kSubExts[] = {L".smi", L".srt", L".ass", L".vtt", L".ssa", L".sami"};

bool IsSubtitleExt(const std::wstring& path) {
    for (auto e : kSubExts) if (HasExt(path, e)) return true;
    return false;
}

namespace {
// UTF-8 (with or without BOM), UTF-16 LE/BE, otherwise Korean ANSI (CP949) — the usual encodings of .smi/.srt files
std::wstring DecodeText(const std::vector<uint8_t>& b) {
    if (b.size() >= 2 && b[0] == 0xFF && b[1] == 0xFE) return std::wstring((const wchar_t*)(b.data() + 2), (b.size() - 2) / 2);
    if (b.size() >= 2 && b[0] == 0xFE && b[1] == 0xFF) {
        std::wstring w((b.size() - 2) / 2, L'\0');
        for (size_t i = 0; i < w.size(); ++i) w[i] = (wchar_t)(b[2 + i * 2] << 8 | b[3 + i * 2]);
        return w;
    }
    size_t skip = (b.size() >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) ? 3 : 0;
    const char* p = (const char*)b.data() + skip;
    int n = (int)(b.size() - skip);
    if (n <= 0) return L"";
    int w = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, n, nullptr, 0);
    UINT cp = CP_UTF8;
    if (w <= 0) {
        cp = 949;
        w = MultiByteToWideChar(cp, 0, p, n, nullptr, 0);
        if (w <= 0) { cp = CP_ACP; w = MultiByteToWideChar(cp, 0, p, n, nullptr, 0); }
    }
    std::wstring out(w > 0 ? w : 0, L'\0');
    if (w > 0) MultiByteToWideChar(cp, 0, p, n, &out[0], w);
    return out;
}
bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    GetFileSizeEx(h, &sz);
    bool ok = sz.QuadPart > 0 && sz.QuadPart < (64LL << 20);
    if (ok) {
        out.resize((size_t)sz.QuadPart);
        DWORD rd = 0;
        ok = ReadFile(h, out.data(), (DWORD)out.size(), &rd, nullptr) && rd == out.size();
    }
    CloseHandle(h);
    return ok;
}
}  // namespace

SubTrack* SubLoad(const std::wstring& path, std::wstring& err) {
    std::vector<uint8_t> b;
    if (!ReadFileBytes(path, b)) { err = T(L"자막 파일을 읽을 수 없습니다."); return nullptr; }
    std::wstring text = DecodeText(b);
    auto* t = new SubTrack();
    t->path = path;
    if (HasExt(path, L".smi") || HasExt(path, L".sami")) t->cues = subs::ParseSami(text);
    else if (HasExt(path, L".ass") || HasExt(path, L".ssa")) t->cues = subs::ParseAss(text);
    else t->cues = subs::ParseSrtVtt(text);
    if (t->cues.empty()) {  // wrong extension? try the other parsers
        t->cues = subs::ParseSrtVtt(text);
        if (t->cues.empty()) t->cues = subs::ParseSami(text);
        if (t->cues.empty()) t->cues = subs::ParseAss(text);
    }
    if (t->cues.empty()) { delete t; err = T(L"자막 내용을 찾지 못했습니다."); return nullptr; }
    return t;
}
void SubFree(SubTrack* t) { delete t; }
std::wstring SubTextAt(const SubTrack* t, double sec) { return t ? subs::TextAt(t->cues, sec - t->offset) : L""; }
std::wstring SubPath(const SubTrack* t) { return t ? t->path : L""; }
double SubOffset(const SubTrack* t) { return t ? t->offset : 0; }
void SubShift(SubTrack* t, double d) { if (t) t->offset = d == 0 ? 0 : t->offset + d; }

// movie.mp4 -> movie.smi / movie.srt / ... then movie.ko.srt, movie.kor.smi, movie.en.srt ... (Korean first)
std::wstring SubFindFor(const std::wstring& video) {
    size_t slash = video.find_last_of(L"\\/");
    std::wstring dir = slash == std::wstring::npos ? L"" : video.substr(0, slash + 1);
    std::wstring name = slash == std::wstring::npos ? video : video.substr(slash + 1);
    size_t dot = name.find_last_of(L'.');
    std::wstring stem = dot == std::wstring::npos ? name : name.substr(0, dot);
    for (auto e : kSubExts) {
        std::wstring p = dir + stem + e;
        if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p;
    }
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + stem + L".*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return L"";
    std::wstring best;
    int bestScore = -1;
    do {
        std::wstring f = fd.cFileName;
        if (!IsSubtitleExt(f) || (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        std::wstring low = f;
        for (auto& c : low) c = (wchar_t)towlower(c);
        int score = 1;
        if (low.find(L".ko.") != std::wstring::npos || low.find(L".kor") != std::wstring::npos || low.find(L".kr.") != std::wstring::npos ||
            low.find(L"korean") != std::wstring::npos || low.find(L"한글") != std::wstring::npos)
            score = 3;
        else if (low.find(L".en.") != std::wstring::npos || low.find(L".eng") != std::wstring::npos)
            score = 2;
        if (score > bestScore) { bestScore = score; best = dir + f; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return best;
}
