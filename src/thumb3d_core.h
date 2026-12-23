// Smart Viewer - embedded preview images of 3D scene files (portable core, no Windows API)
//   .max   : OLE compound file, "\x05SummaryInformation" PIDSI_THUMBNAIL (CF_DIB or CF_METAFILEPICT/WMF with a DIB)
//   .blend : "TEST" file block (bottom-up RGBA)
//   .skp   : PNG after the header (decoded by the caller)
// Requires: struct Pixels { int w, h; std::vector<uint32_t> px; } (premultiplied BGRA, top-down)
#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace t3d {

using Reader = std::function<bool(uint64_t off, void* buf, size_t len)>;

inline uint16_t U16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
inline uint32_t U32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
inline int32_t I32(const uint8_t* p) { return (int32_t)U32(p); }
inline uint64_t U64(const uint8_t* p) { return (uint64_t)U32(p) | (uint64_t)U32(p + 4) << 32; }

// ---------------------------------------------------------------- OLE compound file (read only, streams only)
struct Cfb {
    Reader rd;
    uint64_t fileSize = 0;
    uint32_t shift = 9, ss = 512, mss = 64, cutoff = 4096;
    std::vector<uint32_t> fat, minifat;
    struct Dir { std::u16string name; uint8_t type = 0; uint32_t start = 0; uint64_t size = 0; };
    std::vector<Dir> dirs;
    std::vector<uint8_t> mini;  // the mini stream (root entry data)

    static const uint32_t kEnd = 0xFFFFFFFE, kFree = 0xFFFFFFFF;

    bool sector(uint32_t sid, uint8_t* buf) const { return rd(((uint64_t)sid + 1) << shift, buf, ss); }
    bool chain(uint32_t start, const std::vector<uint32_t>& table, std::vector<uint32_t>& out, size_t limit) const {
        out.clear();
        for (uint32_t s = start; s != kEnd && s != kFree; s = table[s]) {
            if (s >= table.size() || out.size() > limit) return false;
            out.push_back(s);
        }
        return true;
    }
    bool readBig(uint32_t start, uint64_t size, std::vector<uint8_t>& out) const {
        std::vector<uint32_t> c;
        if (!chain(start, fat, c, fat.size())) return false;
        out.resize((size_t)c.size() * ss);
        for (size_t i = 0; i < c.size(); ++i)
            if (!sector(c[i], &out[i * ss])) return false;
        if (size != (uint64_t)-1) { if (out.size() < size) return false; out.resize((size_t)size); }
        return true;
    }
    bool open() {
        uint8_t h[512];
        if (!rd(0, h, 512)) return false;
        static const uint8_t sig[8] = {0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1};
        if (memcmp(h, sig, 8) != 0) return false;
        shift = U16(h + 0x1E);
        if (shift != 9 && shift != 12) return false;
        ss = 1u << shift;
        mss = 1u << U16(h + 0x20);
        uint32_t nFat = U32(h + 0x2C), dirStart = U32(h + 0x30);
        cutoff = U32(h + 0x38);
        uint32_t miniStart = U32(h + 0x3C), nMini = U32(h + 0x40), difat = U32(h + 0x44), nDifat = U32(h + 0x48);
        if (nFat > (1u << 22)) return false;
        // FAT sector list from the header DIFAT and any DIFAT sectors
        std::vector<uint32_t> fatSecs;
        for (int i = 0; i < 109 && fatSecs.size() < nFat; ++i) fatSecs.push_back(U32(h + 0x4C + 4 * i));
        std::vector<uint8_t> buf(ss);
        for (uint32_t k = 0, s = difat; k < nDifat && s != kEnd && s != kFree && fatSecs.size() < nFat; ++k) {
            if (!sector(s, buf.data())) return false;
            for (uint32_t i = 0; i + 1 < ss / 4 && fatSecs.size() < nFat; ++i) fatSecs.push_back(U32(&buf[i * 4]));
            s = U32(&buf[ss - 4]);
        }
        fat.clear();
        fat.reserve((size_t)nFat * (ss / 4));
        for (uint32_t s : fatSecs) {
            if (!sector(s, buf.data())) return false;
            for (uint32_t i = 0; i < ss / 4; ++i) fat.push_back(U32(&buf[i * 4]));
        }
        // directory
        std::vector<uint8_t> dir;
        if (!readBig(dirStart, (uint64_t)-1, dir)) return false;
        for (size_t o = 0; o + 128 <= dir.size(); o += 128) {
            Dir d;
            int nameLen = U16(&dir[o + 64]);
            for (int i = 0; i + 2 < nameLen && i < 64; i += 2) d.name.push_back((char16_t)U16(&dir[o + i]));
            d.type = dir[o + 66];
            d.start = U32(&dir[o + 116]);
            d.size = U32(&dir[o + 120]);
            if (shift == 12) d.size |= (uint64_t)U32(&dir[o + 124]) << 32;
            dirs.push_back(d);
        }
        if (dirs.empty() || dirs[0].type != 5) return false;
        // mini FAT + mini stream
        if (nMini) {
            std::vector<uint8_t> mf;
            if (!readBig(miniStart, (uint64_t)-1, mf)) return false;
            for (size_t i = 0; i + 4 <= mf.size(); i += 4) minifat.push_back(U32(&mf[i]));
            if (!readBig(dirs[0].start, dirs[0].size, mini)) return false;
        }
        return true;
    }
    bool read(const std::u16string& name, std::vector<uint8_t>& out) const {
        for (auto& d : dirs) {
            if (d.type != 2 || d.name != name) continue;
            if (d.size > (256u << 20)) return false;
            if (d.size >= cutoff) return readBig(d.start, d.size, out);
            std::vector<uint32_t> c;
            if (!chain(d.start, minifat, c, minifat.size())) return false;
            out.clear();
            for (uint32_t s : c) {
                size_t o = (size_t)s * mss;
                if (o + mss > mini.size()) return false;
                out.insert(out.end(), mini.begin() + o, mini.begin() + o + mss);
            }
            if (out.size() < d.size) return false;
            out.resize((size_t)d.size);
            return true;
        }
        return false;
    }
};

// ---------------------------------------------------------------- DIB -> Pixels
template <class PixelsT>
bool DibToPixels(const uint8_t* p, size_t n, PixelsT& out) {
    if (n < 40) return false;
    uint32_t hs = U32(p);
    int32_t w = I32(p + 4), h = I32(p + 8);
    int bpp = U16(p + 14);
    uint32_t comp = U32(p + 16), used = U32(p + 32);
    if (hs < 40 || hs > n || w <= 0 || h == 0 || w > 16384 || std::abs(h) > 16384) return false;
    if (!(comp == 0 || (comp == 3 && (bpp == 32)))) return false;
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32) return false;
    size_t pal = 0;
    if (bpp <= 8) pal = used ? used : (1u << bpp);
    size_t off = hs + (comp == 3 && hs == 40 ? 12 : 0) + pal * 4;
    size_t stride = (((size_t)w * bpp + 31) / 32) * 4;
    int ah = std::abs(h);
    if (off + stride * ah > n) return false;
    const uint8_t* palp = p + hs;
    out.w = w;
    out.h = ah;
    out.px.assign((size_t)w * ah, 0);
    bool anyAlpha = false;
    for (int y = 0; y < ah; ++y) {
        const uint8_t* row = p + off + stride * (size_t)(h > 0 ? ah - 1 - y : y);
        uint32_t* dst = &out.px[(size_t)y * w];
        for (int x = 0; x < w; ++x) {
            uint32_t c;
            if (bpp == 24) c = row[x * 3] | row[x * 3 + 1] << 8 | row[x * 3 + 2] << 16 | 0xFF000000u;
            else if (bpp == 32) { c = U32(row + x * 4); if (c >> 24) anyAlpha = true; }
            else {
                int idx = bpp == 8 ? row[x] : bpp == 4 ? (row[x >> 1] >> ((x & 1) ? 0 : 4)) & 15 : (row[x >> 3] >> (7 - (x & 7))) & 1;
                if ((size_t)idx >= pal) idx = 0;
                c = (palp[idx * 4] | palp[idx * 4 + 1] << 8 | palp[idx * 4 + 2] << 16) | 0xFF000000u;
            }
            dst[x] = c;
        }
    }
    if (bpp == 32) {
        if (!anyAlpha) for (auto& c : out.px) c |= 0xFF000000u;
        else for (auto& c : out.px) {  // straight -> premultiplied
            uint32_t a = c >> 24;
            if (a == 255) continue;
            uint32_t r = ((c >> 16) & 255) * a / 255, g = ((c >> 8) & 255) * a / 255, b = (c & 255) * a / 255;
            c = a << 24 | r << 16 | g << 8 | b;
        }
    }
    return true;
}

// Finds the bitmap inside a Windows metafile (WMF) drawn with StretchDIB / DIBStretchBlt / DIBBitBlt / SetDIBitsToDevice.
template <class PixelsT>
bool WmfToPixels(const uint8_t* w, size_t n, PixelsT& out) {
    if (n >= 22 && U32(w) == 0x9AC6CDD7u) { w += 22; n -= 22; }  // placeable header
    if (n < 18) return false;
    size_t p = (size_t)U16(w + 2) * 2;
    while (p + 6 <= n) {
        uint32_t size = U32(w + p);
        uint16_t fn = U16(w + p + 4);
        if (size < 3 || p + (size_t)size * 2 > n) return false;
        const uint8_t* q = w + p + 6;
        size_t qn = (size_t)size * 2 - 6;
        size_t skip = 0;
        if (fn == 0x0F43) skip = 22;       // META_STRETCHDIB
        else if (fn == 0x0B41) skip = 20;  // META_DIBSTRETCHBLT
        else if (fn == 0x0940) skip = 16;  // META_DIBBITBLT
        else if (fn == 0x0D33) skip = 18;  // META_SETDIBTODEV
        if (skip && qn > skip && DibToPixels(q + skip, qn - skip, out)) return true;
        if (fn == 0) break;
        p += (size_t)size * 2;
    }
    return false;
}

// PIDSI_THUMBNAIL of a SummaryInformation property set. cf = clipboard format; data points into the stream.
inline bool SummaryThumbnail(const std::vector<uint8_t>& s, uint32_t& cf, const uint8_t*& data, size_t& len) {
    if (s.size() < 48 || U16(s.data()) != 0xFFFE) return false;
    uint32_t nSets = U32(&s[24]);
    if (nSets < 1) return false;
    // every bound is checked by subtraction: the offsets come from the file and must not wrap around
    const size_t n = s.size();
    size_t sec = U32(&s[44]);
    if (sec > n || n - sec < 8) return false;
    size_t nProps = U32(&s[sec + 4]);
    if (nProps > (n - sec - 8) / 8) nProps = (n - sec - 8) / 8;
    for (size_t i = 0; i < nProps; ++i) {
        uint32_t pid = U32(&s[sec + 8 + i * 8]), off = U32(&s[sec + 12 + i * 8]);
        if (pid != 0x11) continue;
        if (off > n - sec) return false;
        size_t o = sec + off;
        if (n - o < 16 || (U32(&s[o]) & 0xFFFF) != 0x47 /*VT_CF*/) return false;
        uint32_t size = U32(&s[o + 4]);
        int32_t tag = I32(&s[o + 8]);
        if (size < 8 || size > n - o - 8 || tag != -1) return false;  // -1: Windows clipboard format
        cf = U32(&s[o + 12]);
        data = &s[o + 16];
        len = size - 8;
        return true;
    }
    return false;
}

// "3ds Max Version: 29.00" / "Saved As Version: 29.00" from the DocumentSummaryInformation stream (0 = unknown)
inline int MaxVersionField(const std::vector<uint8_t>& s, const char* key) {
    size_t kl = strlen(key);
    for (size_t i = 0; i + kl < s.size(); ++i) {
        if (memcmp(&s[i], key, kl) != 0) continue;
        int v = 0, digits = 0;
        for (size_t j = i + kl; j < s.size() && s[j] >= '0' && s[j] <= '9' && digits < 4; ++j, ++digits) v = v * 10 + (s[j] - '0');
        return digits ? v : 0;
    }
    return 0;
}
inline int MaxYear(int major) { return major >= 10 ? 1998 + major : major; }  // 29 -> 2027, 12 -> 2010, 9 -> 9

struct MaxInfo { int version = 0, savedAs = 0; };

template <class PixelsT>
bool MaxThumbnail(const Reader& rd, PixelsT& out, MaxInfo& info, std::vector<uint8_t>* wmfOut = nullptr) {
    Cfb c;
    c.rd = rd;
    if (!c.open()) return false;
    std::vector<uint8_t> dsi;
    if (c.read(u"\x05" u"DocumentSummaryInformation", dsi)) {
        info.version = MaxVersionField(dsi, "3ds Max Version: ");
        info.savedAs = MaxVersionField(dsi, "Saved As Version: ");
        if (!info.savedAs) info.savedAs = info.version;
    }
    std::vector<uint8_t> si;
    if (!c.read(u"\x05" u"SummaryInformation", si)) return false;
    uint32_t cf = 0;
    const uint8_t* data = nullptr;
    size_t len = 0;
    if (!SummaryThumbnail(si, cf, data, len)) return false;
    if (cf == 8 /*CF_DIB*/) return DibToPixels(data, len, out);
    if (cf == 3 /*CF_METAFILEPICT*/ && len > 8) {
        if (WmfToPixels(data + 8, len - 8, out)) return true;
        if (wmfOut) wmfOut->assign(data, data + len);  // let the caller play it
    }
    return false;
}

// ---------------------------------------------------------------- Blender
// Returns 1 = ok, 0 = no thumbnail, -1 = compressed file (not supported)
template <class PixelsT>
int BlendThumbnail(const Reader& rd, PixelsT& out, std::string& version) {
    uint8_t h[17];
    if (!rd(0, h, 12)) return 0;
    if ((h[0] == 0x28 && h[1] == 0xB5 && h[2] == 0x2F && h[3] == 0xFD) || (h[0] == 0x1F && h[1] == 0x8B)) return -1;
    if (memcmp(h, "BLENDER", 7) != 0) return 0;
    uint64_t pos;
    int bheadKind;  // 4 = BHead4, 8 = SmallBHead8, 16 = LargeBHead8
    bool little;
    if (h[7] == '-' || h[7] == '_') {  // legacy: BLENDER + ptr + endian + 3 digits
        bheadKind = h[7] == '-' ? 8 : 4;
        little = h[8] == 'v';
        int v = (h[9] - '0') * 100 + (h[10] - '0') * 10 + (h[11] - '0');
        char b[16];
        snprintf(b, sizeof b, v / 100 <= 2 ? "%d.%02d" : "%d.%d", v / 100, v % 100);
        version = b;
        pos = 12;
    } else {  // BLENDER17-01v0500
        if (!rd(0, h, 17)) return 0;
        int hdr = (h[7] - '0') * 10 + (h[8] - '0');
        if (hdr != 17 || h[9] != '-') return 0;
        bheadKind = 16;
        little = h[12] == 'v';
        int v = (h[13] - '0') * 1000 + (h[14] - '0') * 100 + (h[15] - '0') * 10 + (h[16] - '0');
        char b[16];
        snprintf(b, sizeof b, "%d.%d", v / 100, v % 100);
        version = b;
        pos = 17;
    }
    if (!little) return 0;
    for (int guard = 0; guard < 64; ++guard) {
        uint8_t b[32];
        size_t hl = bheadKind == 16 ? 32 : bheadKind == 8 ? 24 : 20;
        if (!rd(pos, b, hl)) return 0;
        uint64_t len = bheadKind == 16 ? U64(b + 16) : U32(b + 4);
        pos += hl;
        if (memcmp(b, "TEST", 4) == 0) {
            if (len < 8 || len > (64u << 20)) return 0;
            std::vector<uint8_t> d((size_t)len);
            if (!rd(pos, d.data(), d.size())) return 0;
            int w = I32(&d[0]), hh = I32(&d[4]);
            if (w <= 0 || hh <= 0 || w > 4096 || hh > 4096 || 8 + (size_t)w * hh * 4 > d.size()) return 0;
            out.w = w;
            out.h = hh;
            out.px.resize((size_t)w * hh);
            for (int y = 0; y < hh; ++y) {
                const uint8_t* row = &d[8 + (size_t)(hh - 1 - y) * w * 4];  // stored bottom-up
                for (int x = 0; x < w; ++x) {
                    uint32_t r = row[x * 4], g = row[x * 4 + 1], bl = row[x * 4 + 2], a = row[x * 4 + 3];
                    out.px[(size_t)y * w + x] = a << 24 | (r * a / 255) << 16 | (g * a / 255) << 8 | (bl * a / 255);
                }
            }
            return 1;
        }
        if (memcmp(b, "REND", 4) != 0 && memcmp(b, "GLOB", 4) != 0) return 0;  // the thumbnail comes first
        pos += len;
    }
    return 0;
}

// ---------------------------------------------------------------- SketchUp
// Finds the embedded PNG (offset into buf) and the version "{21.0.391}" -> 21
inline bool SkpLocate(const std::vector<uint8_t>& buf, size_t& pngOff, int& major) {
    static const uint8_t ffs[4] = {0xFF, 0xFE, 0xFF, 0x0E};
    if (buf.size() < 64 || memcmp(buf.data(), ffs, 4) != 0) return false;
    major = 0;
    for (size_t i = 32; i + 4 < buf.size() && i < 200; i += 1)
        if (buf[i] == '{' && buf[i + 1] == 0) {
            for (size_t j = i + 2; j + 1 < buf.size() && buf[j] >= '0' && buf[j] <= '9' && buf[j + 1] == 0; j += 2) major = major * 10 + (buf[j] - '0');
            break;
        }
    static const uint8_t png[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    for (size_t i = 0; i + 8 <= buf.size(); ++i)
        if (buf[i] == 0x89 && memcmp(&buf[i], png, 8) == 0) { pngOff = i; return true; }
    return false;
}
inline int SkpYear(int major) { return major >= 13 ? 2000 + major : major; }

}  // namespace t3d
