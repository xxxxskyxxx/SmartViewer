// Smart Viewer - minimal JSON reader/writer for session files
#include "common.h"

const JVal* JVal::get(const wchar_t* key) const {
    if (t != Obj) return nullptr;
    for (auto& kv : o) if (kv.first == key) return &kv.second;
    return nullptr;
}
double JVal::num(const wchar_t* key, double def) const {
    const JVal* v = get(key);
    return (v && v->t == Num) ? v->n : def;
}
bool JVal::boolean(const wchar_t* key, bool def) const {
    const JVal* v = get(key);
    return (v && v->t == Bool) ? v->b : def;
}
std::wstring JVal::str(const wchar_t* key, const std::wstring& def) const {
    const JVal* v = get(key);
    return (v && v->t == Str) ? v->s : def;
}

namespace {
struct Parser {
    const std::wstring& s;
    size_t i = 0;
    explicit Parser(const std::wstring& src) : s(src) {}
    void ws() { while (i < s.size() && (s[i] == L' ' || s[i] == L'\t' || s[i] == L'\r' || s[i] == L'\n' || s[i] == 0xFEFF)) ++i; }
    bool lit(const wchar_t* w) {
        size_t n = wcslen(w);
        if (s.compare(i, n, w) == 0) { i += n; return true; }
        return false;
    }
    bool str(std::wstring& out) {
        if (i >= s.size() || s[i] != L'"') return false;
        ++i;
        out.clear();
        while (i < s.size()) {
            wchar_t c = s[i++];
            if (c == L'"') return true;
            if (c == L'\\') {
                if (i >= s.size()) return false;
                wchar_t e = s[i++];
                switch (e) {
                    case L'"': out += L'"'; break;
                    case L'\\': out += L'\\'; break;
                    case L'/': out += L'/'; break;
                    case L'b': out += L'\b'; break;
                    case L'f': out += L'\f'; break;
                    case L'n': out += L'\n'; break;
                    case L'r': out += L'\r'; break;
                    case L't': out += L'\t'; break;
                    case L'u': {
                        if (i + 4 > s.size()) return false;
                        unsigned v = 0;
                        for (int k = 0; k < 4; ++k) {
                            wchar_t h = s[i++];
                            v <<= 4;
                            if (h >= L'0' && h <= L'9') v |= h - L'0';
                            else if (h >= L'a' && h <= L'f') v |= h - L'a' + 10;
                            else if (h >= L'A' && h <= L'F') v |= h - L'A' + 10;
                            else return false;
                        }
                        out += (wchar_t)v;
                        break;
                    }
                    default: return false;
                }
            } else {
                out += c;
            }
        }
        return false;
    }
    bool value(JVal& v, int depth) {
        if (depth > 64) return false;
        ws();
        if (i >= s.size()) return false;
        wchar_t c = s[i];
        if (c == L'{') {
            ++i;
            v.t = JVal::Obj;
            ws();
            if (i < s.size() && s[i] == L'}') { ++i; return true; }
            for (;;) {
                ws();
                std::wstring k;
                if (!str(k)) return false;
                ws();
                if (i >= s.size() || s[i] != L':') return false;
                ++i;
                JVal child;
                if (!value(child, depth + 1)) return false;
                v.o.emplace_back(std::move(k), std::move(child));
                ws();
                if (i < s.size() && s[i] == L',') { ++i; continue; }
                if (i < s.size() && s[i] == L'}') { ++i; return true; }
                return false;
            }
        }
        if (c == L'[') {
            ++i;
            v.t = JVal::Arr;
            ws();
            if (i < s.size() && s[i] == L']') { ++i; return true; }
            for (;;) {
                JVal child;
                if (!value(child, depth + 1)) return false;
                v.a.push_back(std::move(child));
                ws();
                if (i < s.size() && s[i] == L',') { ++i; continue; }
                if (i < s.size() && s[i] == L']') { ++i; return true; }
                return false;
            }
        }
        if (c == L'"') { v.t = JVal::Str; return str(v.s); }
        if (lit(L"true")) { v.t = JVal::Bool; v.b = true; return true; }
        if (lit(L"false")) { v.t = JVal::Bool; v.b = false; return true; }
        if (lit(L"null")) { v.t = JVal::Null; return true; }
        size_t start = i;
        while (i < s.size() && (iswdigit(s[i]) || s[i] == L'-' || s[i] == L'+' || s[i] == L'.' || s[i] == L'e' || s[i] == L'E')) ++i;
        if (start == i) return false;
        v.t = JVal::Num;
        v.n = wcstod(s.substr(start, i - start).c_str(), nullptr);
        return true;
    }
};
}  // namespace

bool JParse(const std::wstring& text, JVal& out) {
    Parser p(text);
    out = JVal();
    if (!p.value(out, 0)) return false;
    p.ws();
    return p.i == text.size();
}

std::wstring JEsc(const std::wstring& s) {
    std::wstring r;
    r.reserve(s.size() + 8);
    for (wchar_t c : s) {
        switch (c) {
            case L'"': r += L"\\\""; break;
            case L'\\': r += L"\\\\"; break;
            case L'\n': r += L"\\n"; break;
            case L'\r': r += L"\\r"; break;
            case L'\t': r += L"\\t"; break;
            default:
                if (c < 0x20) {
                    wchar_t b[8];
                    swprintf(b, 8, L"\\u%04x", (unsigned)c);
                    r += b;
                } else {
                    r += c;
                }
        }
    }
    return r;
}

bool ReadTextFileUtf8(const std::wstring& path, std::wstring& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart > 64 * 1024 * 1024) { CloseHandle(h); return false; }
    std::string buf((size_t)sz.QuadPart, '\0');
    DWORD rd = 0;
    BOOL ok = buf.empty() ? TRUE : ReadFile(h, &buf[0], (DWORD)buf.size(), &rd, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    size_t off = (buf.size() >= 3 && (BYTE)buf[0] == 0xEF && (BYTE)buf[1] == 0xBB && (BYTE)buf[2] == 0xBF) ? 3 : 0;
    int n = MultiByteToWideChar(CP_UTF8, 0, buf.data() + off, (int)(buf.size() - off), nullptr, 0);
    out.assign(n, L'\0');
    if (n) MultiByteToWideChar(CP_UTF8, 0, buf.data() + off, (int)(buf.size() - off), &out[0], n);
    return true;
}

bool WriteTextFileUtf8(const std::wstring& path, const std::wstring& text) {
    int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    std::string buf(n, '\0');
    if (n) WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), &buf[0], n, nullptr, nullptr);
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    BOOL ok = buf.empty() ? TRUE : WriteFile(h, buf.data(), (DWORD)buf.size(), &wr, nullptr);
    CloseHandle(h);
    if (!ok) { DeleteFileW(tmp.c_str()); return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); return false; }
    return true;
}
