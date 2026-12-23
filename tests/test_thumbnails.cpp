// Native (Linux/macOS) test for thumb3d_core.h: .max thumbnail + version, .blend thumbnail (legacy and 5.0 headers)
//   g++ -std=c++17 -O2 test_thumbnails.cpp -o test_thumbnails && ./test_thumbnails data/testvray.max
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#ifdef _MSC_VER  // MSVC has no fseeko; its off_t is 32-bit
#define fseeko(f, o, w) _fseeki64(f, (long long)(o), w)
#endif
struct Pixels { int w = 0, h = 0; std::vector<uint32_t> px; };
#include "../src/thumb3d_core.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static t3d::Reader FileReader(FILE* f) {
    return [f](uint64_t off, void* b, size_t n) { return fseeko(f, (off_t)off, SEEK_SET) == 0 && fread(b, 1, n, f) == n; };
}
static void WriteBlend(const char* path, bool legacy) {
    // 4x2 thumbnail stored bottom-up: bottom row red, top row blue
    std::vector<uint8_t> test = {4, 0, 0, 0, 2, 0, 0, 0};
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 4; ++x) { uint8_t c[4] = {uint8_t(y ? 0 : 255), 0, uint8_t(y ? 255 : 0), 255}; test.insert(test.end(), c, c + 4); }
    std::vector<uint8_t> rend(24, 'x');
    FILE* f = fopen(path, "wb");
    auto put32 = [&](int64_t v) { fwrite(&v, 4, 1, f); };
    auto put64 = [&](int64_t v) { fwrite(&v, 8, 1, f); };
    auto block = [&](const char* code, const std::vector<uint8_t>& d) {
        fwrite(code, 1, 4, f);
        if (legacy) { put32((int64_t)d.size()); put64(0); put32(0); put32(1); }   // BHead8
        else { put32(0); put64(0); put64((int64_t)d.size()); put64(1); }           // LargeBHead8
        fwrite(d.data(), 1, d.size(), f);
    };
    fputs(legacy ? "BLENDER-v402" : "BLENDER17-01v0500", f);
    block("REND", rend);
    block("TEST", test);
    fclose(f);
}

int main(int argc, char** argv) {
    // .max
    const char* maxPath = argc > 1 ? argv[1] : "data/testvray.max";
    if (FILE* f = fopen(maxPath, "rb")) {
        Pixels p;
        t3d::MaxInfo mi;
        bool ok = t3d::MaxThumbnail(FileReader(f), p, mi);
        printf(".max: ok=%d %dx%d version=%d savedAs=%d -> 3ds Max %d\n", ok, p.w, p.h, mi.version, mi.savedAs, t3d::MaxYear(mi.savedAs));
        CHECK(ok);
        CHECK(p.w == 458 && p.h == 512);
        CHECK(mi.savedAs == 29 && t3d::MaxYear(29) == 2027);
        fclose(f);
    } else {
        printf("skip .max test (%s not found)\n", maxPath);
    }
    CHECK(t3d::MaxYear(12) == 2010 && t3d::MaxYear(9) == 9);
    // .blend
    for (int legacy = 1; legacy >= 0; --legacy) {
        const char* tmp = getenv("TEMP");  // Windows; Linux/macOS use /tmp
        std::string pathS = std::string(tmp ? tmp : "/tmp") + (legacy ? "/sv_test_legacy.blend" : "/sv_test_v50.blend");
        const char* path = pathS.c_str();
        WriteBlend(path, legacy);
        FILE* f = fopen(path, "rb");
        Pixels p;
        std::string ver;
        int r = t3d::BlendThumbnail(FileReader(f), p, ver);
        fclose(f);
        printf(".blend (%s): r=%d %dx%d Blender %s\n", legacy ? "legacy" : "5.0", r, p.w, p.h, ver.c_str());
        CHECK(r == 1 && p.w == 4 && p.h == 2);
        CHECK(ver == (legacy ? "4.2" : "5.0"));
        if (r == 1) { CHECK(p.px[0] == 0xFF0000FFu); CHECK(p.px.back() == 0xFFFF0000u); }  // top row blue, bottom row red (BGRA)
    }
    {   // hostile SummaryInformation streams: offsets chosen so that 32-bit sums wrap around
        auto put = [](std::vector<uint8_t>& s, size_t o, uint32_t v) { for (int i = 0; i < 4; ++i) s[o + i] = (uint8_t)(v >> (8 * i)); };
        uint32_t cf = 0; const uint8_t* d = nullptr; size_t len = 0;
        std::vector<uint8_t> s(64, 0);
        s[0] = 0xFE; s[1] = 0xFF;
        put(s, 24, 1);
        put(s, 44, 0xFFFFFFFCu);  // section offset: +8 wraps to 4
        CHECK(!t3d::SummaryThumbnail(s, cf, d, len));
        put(s, 44, 48);           // section at 48
        put(s, 52, 0xFFFFFFFFu);  // 4 billion properties in a 64-byte stream
        put(s, 56, 0x11);         // PIDSI_THUMBNAIL ...
        put(s, 60, 0xFFFFFFF0u);  // ... at an offset far outside
        CHECK(!t3d::SummaryThumbnail(s, cf, d, len));
        printf("hostile .max summary streams rejected\n");
    }
    printf(fails ? "\n%d FAILED\n" : "\nall thumbnail tests passed\n", fails);
    return fails ? 1 : 0;
}
