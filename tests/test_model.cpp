// Native test for model3d.cpp: loads a generated STL, renders it, and checks that tiled renders
// (what the viewer does when zoomed in) match one full render.
//   see run_tests.sh for the build line (needs ../third_party/ufbx/ufbx.c compiled as C)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "../src/model3d.h"
using namespace m3d;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static bool ReadFile(const std::string& p, std::vector<uint8_t>& o) {
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    o.resize(n);
    bool ok = fread(o.data(), 1, n, f) == (size_t)n;
    fclose(f);
    return ok;
}
static void WriteSphereStl(const char* path, int N) {
    FILE* f = fopen(path, "wb");
    char hdr[80] = {};
    fwrite(hdr, 1, 80, f);
    uint32_t n = 2 * N * N;
    fwrite(&n, 4, 1, f);
    auto P = [&](int i, int j, float* o) {
        double th = M_PI * i / N, ph = 2 * M_PI * j / N, r = 1 + 0.15 * sin(6 * th) * cos(5 * ph);
        o[0] = (float)(r * sin(th) * cos(ph)); o[1] = (float)(r * sin(th) * sin(ph)); o[2] = (float)(r * cos(th));
    };
    for (int i = 0; i < N; ++i)
        for (int j = 0; j < N; ++j) {
            float a[3], b[3], c[3], d[3], z[3] = {0, 0, 0};
            P(i, j, a); P(i + 1, j, b); P(i + 1, j + 1, c); P(i, j + 1, d);
            uint16_t attr = 0;
            fwrite(z, 4, 3, f); fwrite(a, 4, 3, f); fwrite(b, 4, 3, f); fwrite(c, 4, 3, f); fwrite(&attr, 2, 1, f);
            fwrite(z, 4, 3, f); fwrite(a, 4, 3, f); fwrite(c, 4, 3, f); fwrite(d, 4, 3, f); fwrite(&attr, 2, 1, f);
        }
    fclose(f);
}

int main() {
    const char* tmp = getenv("TEMP");  // Windows; Linux/macOS use /tmp
    std::string pathS = std::string(tmp ? tmp : "/tmp") + "/sv_test_sphere.stl";
    const char* path = pathS.c_str();
    WriteSphereStl(path, 120);
    Model M;
    std::string err;
    bool ok = Load(path, M, err, ReadFile, [](const void*, size_t, const std::string&, Tex&) { return false; });
    printf("STL: ok=%d tris=%zu format=%s\n", ok, M.tris(), M.format.c_str());
    CHECK(ok && M.tris() == 2u * 120 * 120 && M.format == "STL");
    if (!ok) return 1;
    View v;
    std::vector<uint32_t> full, a, b;
    Render(M, v, 1280, 960, 0, 0, 1, 1, 800, 600, false, false, full);
    Render(M, v, 1280, 960, 0, 0, 0.5, 1, 400, 600, false, false, a);
    Render(M, v, 1280, 960, 0.5, 0, 1, 1, 400, 600, false, false, b);
    int maxd = 0;
    for (int y = 0; y < 600; ++y)
        for (int x = 0; x < 800; ++x) {
            uint32_t c = full[y * 800 + x], d = x < 400 ? a[y * 400 + x] : b[y * 400 + x - 400];
            for (int s = 0; s < 24; s += 8) maxd = std::max(maxd, std::abs((int)((c >> s) & 255) - (int)((d >> s) & 255)));
        }
    printf("tiles vs full render: max channel difference %d\n", maxd);
    CHECK(maxd <= 2);
    size_t lit = 0;
    for (auto c : full) if ((c & 0xFFFFFF) != 0 && ((c >> 16) & 255) > 0x60) ++lit;
    CHECK(lit > 50000);  // the model covers a good part of the frame
    std::vector<uint32_t> tall;
    Render(M, v, 1280, 960, 0, 0, 1, 1, 300, 15000, true, false, tall);  // forces strip rendering
    CHECK(tall.size() == 300u * 15000);
    printf(fails ? "\n%d FAILED\n" : "all model tests passed\n", fails);
    return fails ? 1 : 0;
}
