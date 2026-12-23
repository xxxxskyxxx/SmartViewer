// Smart Viewer - 3D model preview (FBX / OBJ via ufbx, glTF / GLB via cgltf, STL) and a small software renderer.
// Portable: no Windows API here, so it can be tested on any platform.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace m3d {

struct Tex {
    int w = 0, h = 0;
    std::vector<uint32_t> px;  // premultiplied BGRA, top-down
};
struct Mat {
    float col[4] = {0.78f, 0.78f, 0.80f, 1.f};  // base color (linear-ish 0..1)
    int tex = -1;
};
struct Model {
    std::vector<float> p;    // 9 floats per triangle (world positions)
    std::vector<float> n;    // 9 floats per triangle, or empty (flat shading)
    std::vector<float> t;    // 6 floats per triangle (uv, v already top-down), or empty
    std::vector<uint16_t> m; // material per triangle
    std::vector<Mat> mats;
    std::vector<Tex> texs;
    float lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
    bool truncated = false;  // too many triangles: the rest was skipped
    std::string format;      // "FBX", "OBJ", "glTF", "GLB", "STL"
    size_t tris() const { return m.size(); }
};
struct View {
    float yaw = -35.f, pitch = 22.f;  // degrees
    float zoom = 1.f;                 // dolly (1 = whole model fits)
    bool wire = false;                // edged faces
};

// Reads a whole file (UTF-8 path) — lets the Windows side use wide-char file APIs.
using FileReader = std::function<bool(const std::string& path, std::vector<uint8_t>& out)>;
// Decodes an image either from memory (data/size) or from a file path (data == nullptr).
using ImageDecoder = std::function<bool(const void* data, size_t size, const std::string& path, Tex& out)>;

bool IsModelExt(const std::string& lowerExt);  // ".fbx" ".obj" ".gltf" ".glb" ".stl"
bool Load(const std::string& pathUtf8, Model& out, std::string& err, const FileReader& rd, const ImageDecoder& dec);

// Renders the normalized canvas rect [u0,v0]-[u1,v1] of a canvasW x canvasH view into dw x dh pixels
// (premultiplied BGRA). transparent = alpha 0 background, otherwise a dark studio gradient.
void Render(const Model& m, const View& v, int canvasW, int canvasH, double u0, double v0, double u1, double v1, int dw, int dh,
            bool transparent, bool fast, std::vector<uint32_t>& out);

}  // namespace m3d
