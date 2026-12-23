// Native test for model3d.cpp: loads a generated STL, renders it, and checks that tiled renders
// (what the viewer does when zoomed in) match one full render.
//   see run_tests.sh for the build line (needs ../third_party/ufbx/ufbx.c compiled as C)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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

static void WriteFile(const std::string& p, const void* d, size_t n) {
    FILE* f = fopen(p.c_str(), "wb");
    fwrite(d, 1, n, f);
    fclose(f);
}
// Hostile files: a glTF whose buffer is shorter than declared, one whose index points past the vertices,
// and an OBJ whose texture is on another server (opening it would send the Windows login there).
static void TestHostile(const std::string& dir) {
    auto noTex = [](const void*, size_t, const std::string&, Tex&) { return false; };
    float pos[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
    uint16_t idx[4] = {0, 1, 2, 0};
    uint8_t bin[44];
    memcpy(bin, pos, 36);
    memcpy(bin + 36, idx, 8);
    const char* gltf =
        "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"uri\":\"sv_test_tri.bin\",\"byteLength\":44}],"
        "\"bufferViews\":[{\"buffer\":0,\"byteLength\":36},{\"buffer\":0,\"byteOffset\":36,\"byteLength\":6}],"
        "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
        "{\"bufferView\":1,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}],"
        "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1}]}],"
        "\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}],\"scene\":0}";
    std::string g = dir + "/sv_test_tri.gltf", b = dir + "/sv_test_tri.bin", err;
    WriteFile(g, gltf, strlen(gltf));
    WriteFile(b, bin, 44);
    { Model M; bool ok = Load(g, M, err, ReadFile, noTex); printf("glTF: ok=%d tris=%zu\n", ok, M.tris()); CHECK(ok && M.tris() == 1); }
    WriteFile(b, bin, 20);  // shorter than the declared 44 bytes
    { Model M; bool ok = Load(g, M, err, ReadFile, noTex); printf("glTF, short buffer: ok=%d\n", ok); CHECK(!ok); }
    idx[2] = 7;  // only 3 vertices exist
    memcpy(bin + 36, idx, 8);
    WriteFile(b, bin, 44);
    { Model M; bool ok = Load(g, M, err, ReadFile, noTex); printf("glTF, index out of range: ok=%d\n", ok); CHECK(!ok); }

    {   // an accessor count so large that offset + stride * count wraps around
        std::string big = gltf;
        size_t at = big.find("\"count\":3,\"type\":\"VEC3\"");
        big.replace(at, 9, "\"count\":1537228672809129302");
        std::string g2 = dir + "/sv_test_big.gltf";
        WriteFile(g2, big.data(), big.size());
        Model M; bool ok = Load(g2, M, err, ReadFile, noTex);
        printf("glTF, huge accessor count: ok=%d\n", ok); CHECK(!ok);
    }
    {   // an index accessor (32-bit) with 2^62 entries: 4 * count wraps to 0
        std::string big = gltf;
        size_t at = big.find("\"componentType\":5123,\"count\":3");
        big.replace(at, 30, "\"componentType\":5125,\"count\":4611686018427387904");
        std::string g3 = dir + "/sv_test_bigidx.gltf";
        WriteFile(g3, big.data(), big.size());
        Model M; bool ok = Load(g3, M, err, ReadFile, noTex);
        printf("glTF, huge index count: ok=%d\n", ok); CHECK(!ok);
    }
    {   // FBX whose texture file name points at another server
        const char* fbx =
            "; FBX 7.4.0 project file\nFBXHeaderExtension:  {\n\tFBXHeaderVersion: 1003\n\tFBXVersion: 7400\n}\n"
            "Objects:  {\n\tGeometry: 100, \"Geometry::g\", \"Mesh\" {\n\t\tVertices: *9 {\n\t\t\ta: 0,0,0,1,0,0,0,1,0\n\t\t}\n"
            "\t\tPolygonVertexIndex: *3 {\n\t\t\ta: 0,1,-3\n\t\t}\n"
            "\t\tLayerElementMaterial: 0 {\n\t\t\tMappingInformationType: \"AllSame\"\n\t\t\tReferenceInformationType: \"IndexToDirect\"\n"
            "\t\t\tMaterials: *1 {\n\t\t\t\ta: 0\n\t\t\t}\n\t\t}\n\t}\n"
            "\tModel: 200, \"Model::m\", \"Mesh\" {\n\t}\n"
            "\tMaterial: 300, \"Material::mat\", \"\" {\n\t\tShadingModel: \"phong\"\n\t}\n"
            "\tTexture: 400, \"Texture::t\", \"\" {\n\t\tFileName: \"\\\\sv-test-host.invalid\\share\\tex.png\"\n"
            "\t\tRelativeFilename: \"tex.png\"\n\t}\n}\n"
            "Connections:  {\n\tC: \"OO\",200,0\n\tC: \"OO\",100,200\n\tC: \"OO\",300,200\n\tC: \"OP\",400,300, \"DiffuseColor\"\n}\n";
        WriteFile(dir + "/sv_test_unc.fbx", fbx, strlen(fbx));
        std::vector<std::string> asked;
        Model M;
        bool ok = Load(dir + "/sv_test_unc.fbx", M, err, ReadFile,
                       [&](const void*, size_t, const std::string& p, Tex&) { asked.push_back(p); return false; });
        int remote = 0;
        for (auto& p : asked) if (p.size() > 1 && (p[0] == '\\' || p[0] == '/') && (p[1] == '\\' || p[1] == '/')) ++remote;
        printf("FBX with a texture on another server: ok=%d texture paths tried=%zu remote=%d\n", ok, asked.size(), remote);
        CHECK(ok && !asked.empty() && remote == 0);
    }

    const char* obj = "mtllib sv_test_unc.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nusemtl m\nf 1/1 2/1 3/1\n";
    const char* mtl = "newmtl m\nKd 1 1 1\nmap_Kd \\\\sv-test-host.invalid\\share\\tex.png\n";
    WriteFile(dir + "/sv_test_unc.obj", obj, strlen(obj));
    WriteFile(dir + "/sv_test_unc.mtl", mtl, strlen(mtl));
    std::vector<std::string> asked;
    Model M;
    bool ok = Load(dir + "/sv_test_unc.obj", M, err, ReadFile,
                   [&](const void*, size_t, const std::string& p, Tex&) { asked.push_back(p); return false; });
    int remote = 0;
    for (auto& p : asked) if (p.size() > 1 && (p[0] == '\\' || p[0] == '/') && (p[1] == '\\' || p[1] == '/')) ++remote;
    printf("OBJ with a texture on another server: ok=%d texture paths tried=%zu remote=%d\n", ok, asked.size(), remote);
    CHECK(ok && !asked.empty() && remote == 0);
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
    TestHostile(tmp ? tmp : "/tmp");
    printf(fails ? "\n%d FAILED\n" : "all model tests passed\n", fails);
    return fails ? 1 : 0;
}
