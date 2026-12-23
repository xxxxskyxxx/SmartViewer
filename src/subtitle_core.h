// Smart Viewer - subtitle parsing (portable): SAMI (.smi), SubRip (.srt), WebVTT (.vtt), ASS/SSA
#pragma once
#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>

namespace subs {

struct Cue { double t0 = 0, t1 = 0; std::wstring text; };

inline std::wstring Trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && (iswspace(s[a]) || s[a] == 0xA0)) ++a;
    while (b > a && (iswspace(s[b - 1]) || s[b - 1] == 0xA0)) --b;
    return s.substr(a, b - a);
}
inline std::wstring LowerW(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}
// trims every line, drops empty lines at both ends
inline std::wstring CleanLines(const std::wstring& s) {
    std::vector<std::wstring> lines;
    size_t a = 0;
    while (a <= s.size()) {
        size_t b = s.find(L'\n', a);
        if (b == std::wstring::npos) b = s.size();
        std::wstring l = s.substr(a, b - a);
        while (!l.empty() && l.back() == L'\r') l.pop_back();
        lines.push_back(Trim(l));
        a = b + 1;
    }
    while (!lines.empty() && lines.back().empty()) lines.pop_back();
    size_t first = 0;
    while (first < lines.size() && lines[first].empty()) ++first;
    std::wstring out;
    for (size_t i = first; i < lines.size(); ++i) {
        if (!out.empty()) out += L'\n';
        out += lines[i];
    }
    return out;
}
// &nbsp; &amp; &lt; &gt; &quot; &#123; &#x7B;
inline std::wstring Entities(const std::wstring& s) {
    std::wstring o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != L'&') { o += s[i]; continue; }
        size_t e = s.find(L';', i);
        if (e == std::wstring::npos || e - i > 10) { o += s[i]; continue; }
        std::wstring n = LowerW(s.substr(i + 1, e - i - 1));
        wchar_t c = 0;
        if (n == L"nbsp") c = L' ';
        else if (n == L"amp") c = L'&';
        else if (n == L"lt") c = L'<';
        else if (n == L"gt") c = L'>';
        else if (n == L"quot") c = L'"';
        else if (n == L"apos") c = L'\'';
        else if (!n.empty() && n[0] == L'#') c = (wchar_t)(n.size() > 1 && n[1] == L'x' ? wcstol(n.c_str() + 2, nullptr, 16) : wcstol(n.c_str() + 1, nullptr, 10));
        if (!c) { o += s[i]; continue; }
        o += c;
        i = e;
    }
    return o;
}
// <br> -> newline, other tags removed; {\ass overrides} removed
inline std::wstring StripTags(const std::wstring& s, bool brIsBreak) {
    std::wstring o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'<') {
            size_t e = s.find(L'>', i);
            if (e == std::wstring::npos) break;
            std::wstring tag = LowerW(s.substr(i + 1, e - i - 1));
            if (brIsBreak && tag.compare(0, 2, L"br") == 0) o += L'\n';
            i = e;
            continue;
        }
        if (s[i] == L'{' && i + 1 < s.size() && s[i + 1] == L'\\') {
            size_t e = s.find(L'}', i);
            if (e != std::wstring::npos) { i = e; continue; }
        }
        o += s[i];
    }
    return o;
}

// "01:02:03,456" "02:03.456" "1:02:03.45" -> seconds (-1 on failure)
inline double ParseTime(const std::wstring& s) {
    double parts[3] = {0, 0, 0};
    int n = 0;
    size_t i = 0;
    while (i < s.size() && iswspace(s[i])) ++i;
    double frac = 0;
    while (i < s.size() && n < 3) {
        if (!iswdigit(s[i])) return -1;
        double v = 0;
        while (i < s.size() && iswdigit(s[i])) v = v * 10 + (s[i++] - L'0');
        parts[n++] = v;
        if (i < s.size() && s[i] == L':') { ++i; continue; }
        if (i < s.size() && (s[i] == L',' || s[i] == L'.')) {
            ++i;
            double scale = 0.1;
            while (i < s.size() && iswdigit(s[i])) { frac += (s[i++] - L'0') * scale; scale /= 10; }
        }
        break;
    }
    if (n == 0) return -1;
    double t = 0;
    for (int k = 0; k < n; ++k) t = t * 60 + parts[k];
    return t + frac;
}

inline void Finish(std::vector<Cue>& cues) {
    std::stable_sort(cues.begin(), cues.end(), [](const Cue& a, const Cue& b) { return a.t0 < b.t0; });
    cues.erase(std::remove_if(cues.begin(), cues.end(), [](const Cue& c) { return c.text.empty() || c.t1 <= c.t0; }), cues.end());
}

// SRT and WebVTT: blocks with "start --> end" then text lines
inline std::vector<Cue> ParseSrtVtt(const std::wstring& src) {
    std::vector<Cue> cues;
    std::wstring s = src;
    s.erase(std::remove(s.begin(), s.end(), L'\r'), s.end());
    size_t pos = 0;
    while (pos < s.size()) {
        size_t arrow = s.find(L"-->", pos);
        if (arrow == std::wstring::npos) break;
        size_t ls = s.rfind(L'\n', arrow);
        ls = ls == std::wstring::npos ? 0 : ls + 1;
        size_t le = s.find(L'\n', arrow);
        if (le == std::wstring::npos) le = s.size();
        double t0 = ParseTime(s.substr(ls, arrow - ls));
        std::wstring right = s.substr(arrow + 3, le - arrow - 3);
        double t1 = ParseTime(right);
        size_t te = s.find(L"\n\n", le);
        if (te == std::wstring::npos) te = s.size();
        // a text block ends at a blank line, or right before the next timing line's index
        std::wstring text = le < te ? s.substr(le + 1, te - le - 1) : L"";
        pos = te;
        if (t0 < 0 || t1 < 0) continue;
        Cue c;
        c.t0 = t0;
        c.t1 = t1;
        c.text = CleanLines(Entities(StripTags(text, true)));
        cues.push_back(c);
    }
    Finish(cues);
    return cues;
}

// ASS / SSA: "Dialogue: layer,start,end,style,name,ml,mr,mv,effect,text"
inline std::vector<Cue> ParseAss(const std::wstring& s) {
    std::vector<Cue> cues;
    size_t pos = 0;
    while (pos < s.size()) {
        size_t le = s.find(L'\n', pos);
        if (le == std::wstring::npos) le = s.size();
        std::wstring line = s.substr(pos, le - pos);
        pos = le + 1;
        if (line.compare(0, 9, L"Dialogue:") != 0) continue;
        std::wstring rest = line.substr(9);
        std::vector<std::wstring> f;
        size_t a = 0;
        for (int k = 0; k < 9; ++k) {
            size_t c = rest.find(L',', a);
            if (c == std::wstring::npos) break;
            f.push_back(rest.substr(a, c - a));
            a = c + 1;
        }
        if (f.size() < 9) continue;
        std::wstring text = rest.substr(a);
        while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n')) text.pop_back();
        std::wstring t;
        for (size_t i = 0; i < text.size(); ++i) {
            if (text[i] == L'\\' && i + 1 < text.size() && (text[i + 1] == L'N' || text[i + 1] == L'n')) { t += L'\n'; ++i; continue; }
            if (text[i] == L'\\' && i + 1 < text.size() && text[i + 1] == L'h') { t += L' '; ++i; continue; }
            if (text[i] == L'{') {
                size_t e = text.find(L'}', i);
                if (e != std::wstring::npos) { i = e; continue; }
            }
            t += text[i];
        }
        Cue c;
        c.t0 = ParseTime(f[1]);
        c.t1 = ParseTime(f[2]);
        if (c.t0 < 0 || c.t1 < 0) continue;
        c.text = CleanLines(t);
        cues.push_back(c);
    }
    Finish(cues);
    return cues;
}

// SAMI: <SYNC Start=ms><P Class=KRCC>text<br>... ; picks the Korean class when there are several languages
inline std::vector<Cue> ParseSami(const std::wstring& src) {
    std::wstring low = LowerW(src);
    struct Sync { double t; size_t a, b; };
    std::vector<Sync> syncs;
    size_t p = 0;
    while ((p = low.find(L"<sync", p)) != std::wstring::npos) {
        size_t e = low.find(L'>', p);
        if (e == std::wstring::npos) break;
        std::wstring tag = low.substr(p, e - p);
        size_t st = tag.find(L"start");
        double t = -1;
        if (st != std::wstring::npos) {
            size_t q = st + 5;
            while (q < tag.size() && (tag[q] == L' ' || tag[q] == L'=' || tag[q] == L'"' || tag[q] == L'\'')) ++q;
            if (q < tag.size() && iswdigit(tag[q])) t = wcstod(tag.c_str() + q, nullptr) / 1000.0;
        }
        size_t next = low.find(L"<sync", e);
        size_t body = low.find(L"</body", e);
        size_t end = std::min(next == std::wstring::npos ? low.size() : next, body == std::wstring::npos ? low.size() : body);
        if (t >= 0) syncs.push_back({t, e + 1, end});
        p = e;
    }
    // language classes used in <p class=...>
    auto classOf = [&](size_t a, size_t b) -> std::wstring {
        size_t c = low.find(L"class", a);
        if (c == std::wstring::npos || c >= b) return L"";
        c += 5;
        while (c < b && (low[c] == L' ' || low[c] == L'=' || low[c] == L'"' || low[c] == L'\'')) ++c;
        size_t d = c;
        while (d < b && (iswalnum(low[d]) || low[d] == L'-' || low[d] == L'_')) ++d;
        return low.substr(c, d - c);
    };
    std::vector<std::wstring> classes;
    for (auto& s : syncs) {
        size_t q = s.a;
        while ((q = low.find(L"<p", q)) != std::wstring::npos && q < s.b) {
            size_t e = low.find(L'>', q);
            if (e == std::wstring::npos || e > s.b) break;
            std::wstring c = classOf(q, e);
            if (!c.empty() && std::find(classes.begin(), classes.end(), c) == classes.end()) classes.push_back(c);
            q = e;
        }
    }
    std::wstring want;
    for (auto& c : classes) if (c.find(L"kr") != std::wstring::npos || c.find(L"ko") != std::wstring::npos) { want = c; break; }
    if (want.empty() && !classes.empty()) want = classes[0];
    std::vector<Cue> cues;
    bool open = false;
    for (auto& s : syncs) {
        std::wstring text;
        bool hasP = low.find(L"<p", s.a) < s.b;
        if (!hasP || want.empty()) text = src.substr(s.a, s.b - s.a);
        else {
            size_t q = s.a;
            bool found = false;
            while ((q = low.find(L"<p", q)) != std::wstring::npos && q < s.b) {
                size_t e = low.find(L'>', q);
                if (e == std::wstring::npos || e > s.b) break;
                size_t nextP = low.find(L"<p", e);
                size_t stop = std::min(nextP == std::wstring::npos ? s.b : nextP, s.b);
                if (classOf(q, e) == want) { text += src.substr(e + 1, stop - e - 1); found = true; }
                q = e;
            }
            if (!found) continue;  // this sync belongs to another language
        }
        std::wstring clean = CleanLines(Entities(StripTags(text, true)));
        if (open && !cues.empty()) cues.back().t1 = s.t;
        open = false;
        if (!clean.empty()) {
            Cue c;
            c.t0 = s.t;
            c.t1 = s.t + 6.0;  // until the next sync (or 6 s for the last one)
            c.text = clean;
            cues.push_back(c);
            open = true;
        }
    }
    Finish(cues);
    return cues;
}

// all cues showing at time t, joined
inline std::wstring TextAt(const std::vector<Cue>& cues, double t) {
    std::wstring out;
    auto it = std::upper_bound(cues.begin(), cues.end(), t, [](double v, const Cue& c) { return v < c.t0; });
    // cues are sorted by start; walk back over the ones that started before t
    for (auto k = it; k != cues.begin();) {
        --k;
        if (t - k->t0 > 600) break;
        if (t < k->t1) out = out.empty() ? k->text : k->text + L"\n" + out;
    }
    return out;
}

}  // namespace subs
