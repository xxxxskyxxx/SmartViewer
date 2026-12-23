// Smart Viewer - 3D model loading (ufbx / cgltf / STL) and a multi-threaded software renderer
#include "model3d.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <thread>
#include <unordered_map>

#include "../third_party/ufbx/ufbx.h"
#define CGLTF_IMPLEMENTATION
#include "../third_party/cgltf/cgltf.h"

namespace m3d {
namespace {
const size_t kMaxTris = 3000000;

std::string Lower(std::string s) {
    for (auto& c : s) c = (char)tolower((unsigned char)c);
    return s;
}
std::string ExtOf(const std::string& p) {
    size_t d = p.find_last_of('.'), s = p.find_last_of("/\\");
    if (d == std::string::npos || (s != std::string::npos && d < s)) return "";
    return Lower(p.substr(d));
}
std::string DirOf(const std::string& p) {
    size_t s = p.find_last_of("/\\");
    return s == std::string::npos ? std::string() : p.substr(0, s + 1);
}
std::string BaseOf(const std::string& p) {
    size_t s = p.find_last_of("/\\");
    return s == std::string::npos ? p : p.substr(s + 1);
}

// Server a path would contact: "\\\\host\\share" and "\\\\?\\UNC\\host" -> "host", device paths -> ".", local paths -> "".
std::string RemoteHostOf(const std::string& p) {
    auto sl = [](char c) { return c == '\\' || c == '/'; };
    if (p.size() >= 4 && sl(p[0]) && p[1] == '?' && p[2] == '?' && sl(p[3])) return ".";  // NT prefix "\\??\\": never legitimate here
    if (p.size() < 3 || !sl(p[0]) || !sl(p[1])) return "";
    size_t i = 2;
    if ((p[2] == '?' || p[2] == '.') && p.size() > 3 && sl(p[3])) {
        if (p.find("..") != std::string::npos) return ".";  // Windows re-parses these and ".." can move to another server
        if (p.size() > 8 && Lower(p.substr(4, 3)) == "unc" && sl(p[7])) i = 8;
        else {
            // local only if it is a literal "\\\\?\\X:\\..." path: with '/' or ".." Windows re-parses it and can land on a server
            bool lit = p.compare(0, 4, "\\\\?\\") == 0 && p.size() > 6 && isalpha((unsigned char)p[4]) && p[5] == ':' && p[6] == '\\' &&
                       p.find('/') == std::string::npos && p.find("..") == std::string::npos;
            return lit ? "" : ".";
        }
    }
    size_t e = i;
    while (e < p.size() && !sl(p[e])) ++e;
    return e > i ? Lower(p.substr(i, e - i)) : ".";  // two separators but no host name: not a local path either
}
// A path found inside a model may only be opened if it is local or on the server the model itself came from:
// opening "\\\\other-host\\x" would send the user's Windows login to that host.
bool RefAllowed(const std::string& ref, const std::string& owner) {
    std::string h = RemoteHostOf(ref);
    return h.empty() || (h != "." && h == RemoteHostOf(owner));
}

struct V3 { float x, y, z; };
inline V3 Sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Norm(V3 a) {
    float l = std::sqrt(Dot(a, a));
    return l > 1e-20f ? V3{a.x / l, a.y / l, a.z / l} : V3{0, 0, 1};
}

void Finish(Model& M) {
    if (M.p.empty()) return;
    M.lo[0] = M.lo[1] = M.lo[2] = 1e30f;
    M.hi[0] = M.hi[1] = M.hi[2] = -1e30f;
    for (size_t i = 0; i < M.p.size(); i += 3)
        for (int k = 0; k < 3; ++k) {
            float v = M.p[i + k];
            if (!std::isfinite(v)) continue;
            M.lo[k] = std::min(M.lo[k], v);
            M.hi[k] = std::max(M.hi[k], v);
        }
    if (M.mats.empty()) M.mats.push_back(Mat());
}

// ---------------------------------------------------------------- FBX / OBJ
struct TexCache {
    std::unordered_map<const void*, int> idx;
};
int UfbxTexture(Model& M, TexCache& tc, ufbx_texture* t, const std::string& dir, const ImageDecoder& dec) {
    if (!t) return -1;
    if (t->type != UFBX_TEXTURE_FILE && t->file_textures.count) t = t->file_textures.data[0];
    auto f = tc.idx.find(t);
    if (f != tc.idx.end()) return f->second;
    Tex tex;
    bool ok = false;
    if (t->content.size) ok = dec(t->content.data, t->content.size, "", tex);
    std::vector<std::string> tries;
    if (t->absolute_filename.length) tries.push_back(t->absolute_filename.data);
    if (t->filename.length) tries.push_back(t->filename.data);
    if (t->relative_filename.length) tries.push_back(dir + t->relative_filename.data);
    if (t->filename.length) tries.push_back(dir + BaseOf(t->filename.data));
    if (t->relative_filename.length) tries.push_back(dir + BaseOf(t->relative_filename.data));
    for (size_t i = 0; !ok && i < tries.size(); ++i)
        if (RefAllowed(tries[i], dir)) ok = dec(nullptr, 0, tries[i], tex);
    int id = -1;
    if (ok && tex.w > 0 && tex.h > 0) { id = (int)M.texs.size(); M.texs.push_back(std::move(tex)); }
    tc.idx[t] = id;
    return id;
}

bool UfbxOpen(void* user, ufbx_stream* stream, const char* p, size_t len, const ufbx_open_file_info* info) {
    if (!RefAllowed(std::string(p, len), *(const std::string*)user)) return false;
    return ufbx_default_open_file(nullptr, stream, p, len, info);
}

bool LoadUfbx(const std::string& path, Model& M, std::string& err, const FileReader& rd, const ImageDecoder& dec) {
    std::vector<uint8_t> data;
    if (!rd(path, data)) { err = "read"; return false; }
    ufbx_load_opts o = {};
    o.load_external_files = true;
    o.open_file_cb.fn = UfbxOpen;
    o.open_file_cb.user = (void*)&path;
    o.ignore_missing_external_files = true;
    o.generate_missing_normals = true;
    o.obj_search_mtl_by_filename = true;
    o.target_axes = ufbx_axes_right_handed_y_up;
    o.filename.data = path.c_str();
    o.filename.length = path.size();
    ufbx_error e;
    ufbx_scene* s = ufbx_load_memory(data.data(), data.size(), &o, &e);
    if (!s) { err = "parse"; return false; }
    data.clear();
    data.shrink_to_fit();
    const std::string dir = DirOf(path);
    std::unordered_map<const ufbx_material*, int> matIdx;
    TexCache tc;
    auto material = [&](const ufbx_material* mt) -> int {
        if (!mt) return 0;
        auto f = matIdx.find(mt);
        if (f != matIdx.end()) return f->second;
        Mat m;
        const ufbx_material_map& bc = mt->pbr.base_color;
        const ufbx_material_map& dc = mt->fbx.diffuse_color;
        if (bc.has_value) { m.col[0] = (float)bc.value_vec4.x; m.col[1] = (float)bc.value_vec4.y; m.col[2] = (float)bc.value_vec4.z; }
        else if (dc.has_value) { m.col[0] = (float)dc.value_vec3.x; m.col[1] = (float)dc.value_vec3.y; m.col[2] = (float)dc.value_vec3.z; }
        if (mt->pbr.base_factor.has_value && mt->pbr.base_factor.value_real > 0.05) {
            float k = (float)mt->pbr.base_factor.value_real;
            for (int i = 0; i < 3; ++i) m.col[i] *= k;
        }
        ufbx_texture* tex = bc.texture ? bc.texture : dc.texture;
        m.tex = UfbxTexture(M, tc, tex, dir, dec);
        if (m.tex >= 0) m.col[0] = m.col[1] = m.col[2] = 1.f;  // like 3ds Max / Maya: a diffuse map replaces the color
        int id = (int)M.mats.size();
        if (id >= 65535) id = 0;
        else M.mats.push_back(m);
        matIdx[mt] = id;
        return id;
    };
    M.mats.push_back(Mat());  // 0 = default clay
    std::vector<uint32_t> tri;
    // hidden meshes are skipped, unless nothing is visible (old exporters leave "visible" off everywhere)
    bool anyVisible = false;
    for (size_t ni = 0; ni < s->nodes.count; ++ni)
        if (!s->nodes.data[ni]->is_root && s->nodes.data[ni]->mesh && s->nodes.data[ni]->visible) anyVisible = true;
    for (size_t ni = 0; ni < s->nodes.count && !M.truncated; ++ni) {
        ufbx_node* node = s->nodes.data[ni];
        if (node->is_root || !node->mesh || (anyVisible && !node->visible)) continue;
        ufbx_mesh* mesh = node->mesh;
        tri.resize(mesh->max_face_triangles * 3 + 3);
        ufbx_matrix nm = ufbx_matrix_for_normals(&node->geometry_to_world);
        bool hasN = mesh->vertex_normal.exists, hasT = mesh->vertex_uv.exists;
        for (size_t fi = 0; fi < mesh->num_faces; ++fi) {
            ufbx_face face = mesh->faces.data[fi];
            uint32_t n = ufbx_triangulate_face(tri.data(), tri.size(), mesh, face);
            uint32_t mi = mesh->face_material.count > fi ? mesh->face_material.data[fi] : 0;
            const ufbx_material* mt = node->materials.count > mi ? node->materials.data[mi]
                                      : mesh->materials.count > mi ? mesh->materials.data[mi] : nullptr;
            int mid = material(mt);
            for (uint32_t k = 0; k < n; ++k) {
                if (M.tris() >= kMaxTris) { M.truncated = true; break; }
                for (int c = 0; c < 3; ++c) {
                    uint32_t ix = tri[k * 3 + c];
                    ufbx_vec3 p = ufbx_transform_position(&node->geometry_to_world, ufbx_get_vertex_vec3(&mesh->vertex_position, ix));
                    M.p.push_back((float)p.x); M.p.push_back((float)p.y); M.p.push_back((float)p.z);
                    ufbx_vec3 nn = hasN ? ufbx_transform_direction(&nm, ufbx_get_vertex_vec3(&mesh->vertex_normal, ix)) : ufbx_vec3{0, 1, 0};
                    V3 q = Norm({(float)nn.x, (float)nn.y, (float)nn.z});
                    M.n.push_back(q.x); M.n.push_back(q.y); M.n.push_back(q.z);
                    ufbx_vec2 uv = hasT ? ufbx_get_vertex_vec2(&mesh->vertex_uv, ix) : ufbx_vec2{0, 0};
                    M.t.push_back((float)uv.x); M.t.push_back(1.f - (float)uv.y);  // FBX/OBJ uv origin is bottom-left
                }
                M.m.push_back((uint16_t)mid);
            }
            if (M.truncated) break;
        }
    }
    ufbx_free_scene(s);
    if (M.m.empty()) { err = "empty"; return false; }
    Finish(M);
    return true;
}

// ---------------------------------------------------------------- glTF / GLB
thread_local const FileReader* tl_reader = nullptr;
thread_local const std::string* tl_owner = nullptr;
cgltf_result ReadCb(const cgltf_memory_options*, const cgltf_file_options*, const char* path, cgltf_size* size, void** data) {
    std::vector<uint8_t> b;
    if (!tl_reader || !tl_owner || !RefAllowed(path, *tl_owner) || !(*tl_reader)(path, b)) return cgltf_result_file_not_found;
    // a non-zero *size is the length the glTF declared for this buffer: a shorter file must not pass as that long
    if (*size && b.size() < *size) return cgltf_result_data_too_short;
    void* p = malloc(b.empty() ? 1 : b.size());
    if (!p) return cgltf_result_out_of_memory;
    if (!b.empty()) memcpy(p, b.data(), b.size());
    *size = b.size();
    *data = p;
    return cgltf_result_success;
}
void ReleaseCb(const cgltf_memory_options*, const cgltf_file_options*, void* data, cgltf_size) { free(data); }

// Overflow-safe bounds: the view lies inside its buffer and the accessor inside its view.
// (cgltf_validate adds offset + stride * count itself, which a huge count can wrap around.)
bool ViewFits(const cgltf_buffer_view* v) {
    return v && v->buffer && v->offset <= v->buffer->size && v->size <= v->buffer->size - v->offset;
}
bool ViewOk(const cgltf_buffer_view* v) { return ViewFits(v) && v->buffer->data; }
// count elements of size es, stride apart, starting at off, fit in the view
bool SpanFits(const cgltf_buffer_view* v, size_t off, size_t es, size_t stride, size_t count) {
    if (!ViewFits(v) || !es || !stride || off > v->size || es > v->size - off) return false;
    return count == 0 || count - 1 <= (v->size - off - es) / stride;
}
bool AccFits(const cgltf_accessor* a) {
    size_t es = cgltf_calc_size(a->type, a->component_type);
    if (a->buffer_view && !SpanFits(a->buffer_view, a->offset, es, a->stride ? a->stride : es, a->count)) return false;
    if (a->is_sparse) {
        const cgltf_accessor_sparse& sp = a->sparse;
        size_t is = cgltf_calc_size(cgltf_type_scalar, sp.indices_component_type);
        if (sp.count > a->count || !SpanFits(sp.indices_buffer_view, sp.indices_byte_offset, is, is, sp.count) ||
            !SpanFits(sp.values_buffer_view, sp.values_byte_offset, es, es, sp.count))
            return false;
    }
    return true;
}
bool AccOk(const cgltf_accessor* a) { return a && !a->is_sparse && ViewOk(a->buffer_view) && AccFits(a); }
// Must pass before cgltf_validate runs: validate walks index data by "count" after a size sum that can wrap around.
bool GltfBoundsOk(const cgltf_data* d) {
    for (size_t i = 0; i < d->buffer_views_count; ++i)
        if (d->buffer_views[i].buffer && !ViewFits(&d->buffer_views[i])) return false;
    for (size_t i = 0; i < d->accessors_count; ++i)
        if (!AccFits(&d->accessors[i])) return false;
    return true;
}

int GltfTexture(Model& M, std::map<const cgltf_image*, int>& cache, const cgltf_texture* t, const std::string& dir,
                const cgltf_options& opts, const ImageDecoder& dec) {
    if (!t || !t->image) return -1;
    const cgltf_image* img = t->image;
    auto f = cache.find(img);
    if (f != cache.end()) return f->second;
    Tex tex;
    bool ok = false;
    if (img->buffer_view) {
        const uint8_t* d = ViewOk(img->buffer_view) ? cgltf_buffer_view_data(img->buffer_view) : nullptr;
        if (d) ok = dec(d, img->buffer_view->size, "", tex);
    } else if (img->uri) {
        std::string uri = img->uri;
        if (uri.compare(0, 5, "data:") == 0) {
            size_t c = uri.find(";base64,");
            if (c != std::string::npos) {
                const char* b64 = uri.c_str() + c + 8;
                size_t len = strlen(b64), pad = 0;
                while (len > pad && b64[len - 1 - pad] == '=') ++pad;
                size_t sz = len / 4 * 3 > pad ? len / 4 * 3 - pad : 0;
                void* out = nullptr;
                if (sz && cgltf_load_buffer_base64(&opts, sz, b64, &out) == cgltf_result_success) {
                    ok = dec(out, sz, "", tex);
                    free(out);
                }
            }
        } else {
            std::vector<char> u(uri.begin(), uri.end());
            u.push_back(0);
            cgltf_decode_uri(u.data());
            if (RefAllowed(dir + u.data(), dir)) ok = dec(nullptr, 0, dir + u.data(), tex);
        }
    }
    int id = -1;
    if (ok && tex.w > 0 && tex.h > 0) { id = (int)M.texs.size(); M.texs.push_back(std::move(tex)); }
    cache[img] = id;
    return id;
}

bool LoadGltf(const std::string& path, Model& M, std::string& err, const FileReader& rd, const ImageDecoder& dec) {
    cgltf_options o = {};
    o.file.read = ReadCb;
    o.file.release = ReleaseCb;
    tl_reader = &rd;
    tl_owner = &path;
    cgltf_data* d = nullptr;
    if (cgltf_parse_file(&o, path.c_str(), &d) != cgltf_result_success) { tl_reader = nullptr; tl_owner = nullptr; err = "parse"; return false; }
    // cgltf_validate: every accessor fits its buffer view, every view fits its buffer, every index is in range
    if (cgltf_load_buffers(&o, d, path.c_str()) != cgltf_result_success || !GltfBoundsOk(d) || cgltf_validate(d) != cgltf_result_success) {
        cgltf_free(d); tl_reader = nullptr; tl_owner = nullptr; err = "buffers"; return false;
    }
    const std::string dir = DirOf(path);
    std::map<const cgltf_material*, int> matIdx;
    std::map<const cgltf_image*, int> texCache;
    M.mats.push_back(Mat());
    bool draco = false;
    auto material = [&](const cgltf_material* mt) -> int {
        if (!mt) return 0;
        auto f = matIdx.find(mt);
        if (f != matIdx.end()) return f->second;
        Mat m;
        const cgltf_texture* tx = nullptr;
        if (mt->has_pbr_metallic_roughness) {
            for (int i = 0; i < 4; ++i) m.col[i] = mt->pbr_metallic_roughness.base_color_factor[i];
            tx = mt->pbr_metallic_roughness.base_color_texture.texture;
        } else if (mt->has_pbr_specular_glossiness) {
            for (int i = 0; i < 4; ++i) m.col[i] = mt->pbr_specular_glossiness.diffuse_factor[i];
            tx = mt->pbr_specular_glossiness.diffuse_texture.texture;
        } else {
            m.col[0] = m.col[1] = m.col[2] = 1.f;
        }
        m.tex = GltfTexture(M, texCache, tx, dir, o, dec);
        int id = (int)M.mats.size();
        if (id >= 65535) id = 0;
        else M.mats.push_back(m);
        matIdx[mt] = id;
        return id;
    };
    for (size_t ni = 0; ni < d->nodes_count && !M.truncated; ++ni) {
        const cgltf_node* node = &d->nodes[ni];
        if (!node->mesh) continue;
        float w[16];
        cgltf_node_transform_world(node, w);
        // normal matrix: inverse transpose of the upper 3x3 (column-major w)
        float a = w[0], b = w[4], c = w[8], dd = w[1], e = w[5], f = w[9], g = w[2], h = w[6], i9 = w[10];
        float A = e * i9 - f * h, B = -(dd * i9 - f * g), C = dd * h - e * g;
        float D = -(b * i9 - c * h), E = a * i9 - c * g, F = -(a * h - b * g);
        float G = b * f - c * e, H = -(a * f - c * dd), I = a * e - b * dd;
        for (size_t pi = 0; pi < node->mesh->primitives_count && !M.truncated; ++pi) {
            const cgltf_primitive& pr = node->mesh->primitives[pi];
            if (pr.has_draco_mesh_compression) { draco = true; continue; }
            if (pr.type != cgltf_primitive_type_triangles) continue;
            const cgltf_accessor *ap = nullptr, *an = nullptr, *at = nullptr;
            for (size_t k = 0; k < pr.attributes_count; ++k) {
                const cgltf_attribute& at0 = pr.attributes[k];
                if (at0.type == cgltf_attribute_type_position) ap = at0.data;
                else if (at0.type == cgltf_attribute_type_normal) an = at0.data;
                else if (at0.type == cgltf_attribute_type_texcoord && at0.index == 0) at = at0.data;
            }
            if (!AccOk(ap) || !ap->count || (pr.indices && !AccOk(pr.indices))) continue;
            if (!AccOk(an)) an = nullptr;
            if (!AccOk(at)) at = nullptr;
            size_t count = pr.indices ? pr.indices->count : ap->count;
            int mid = material(pr.material);
            for (size_t k = 0; k + 2 < count; k += 3) {
                if (M.tris() >= kMaxTris) { M.truncated = true; break; }
                V3 P[3];
                for (int cc = 0; cc < 3; ++cc) {
                    size_t ix = pr.indices ? cgltf_accessor_read_index(pr.indices, k + cc) : k + cc;
                    float v[3] = {0, 0, 0}, nn[3] = {0, 1, 0}, uv[2] = {0, 0};
                    if (ix >= ap->count) ix = 0;
                    cgltf_accessor_read_float(ap, ix, v, 3);
                    P[cc] = {w[0] * v[0] + w[4] * v[1] + w[8] * v[2] + w[12], w[1] * v[0] + w[5] * v[1] + w[9] * v[2] + w[13],
                             w[2] * v[0] + w[6] * v[1] + w[10] * v[2] + w[14]};
                    M.p.push_back(P[cc].x); M.p.push_back(P[cc].y); M.p.push_back(P[cc].z);
                    if (an) {
                        if (ix < an->count) cgltf_accessor_read_float(an, ix, nn, 3);
                        V3 q = Norm({A * nn[0] + B * nn[1] + C * nn[2], D * nn[0] + E * nn[1] + F * nn[2], G * nn[0] + H * nn[1] + I * nn[2]});
                        M.n.push_back(q.x); M.n.push_back(q.y); M.n.push_back(q.z);
                    }
                    if (at && ix < at->count) cgltf_accessor_read_float(at, ix, uv, 2);
                    M.t.push_back(uv[0]); M.t.push_back(uv[1]);
                }
                if (!an) {  // flat normal for this triangle
                    V3 q = Norm(Cross(Sub(P[1], P[0]), Sub(P[2], P[0])));
                    for (int cc = 0; cc < 3; ++cc) { M.n.push_back(q.x); M.n.push_back(q.y); M.n.push_back(q.z); }
                }
                M.m.push_back((uint16_t)mid);
            }
        }
    }
    cgltf_free(d);
    tl_reader = nullptr;
    tl_owner = nullptr;
    if (M.m.empty()) { err = draco ? "draco" : "empty"; return false; }
    Finish(M);
    return true;
}

// ---------------------------------------------------------------- STL (binary / ASCII), Z-up -> Y-up
bool LoadStl(const std::string& path, Model& M, std::string& err, const FileReader& rd) {
    std::vector<uint8_t> b;
    if (!rd(path, b)) { err = "read"; return false; }
    M.mats.push_back(Mat());
    auto add = [&](const float* v) {  // v: 9 floats
        V3 P[3];
        for (int c = 0; c < 3; ++c) P[c] = {v[c * 3], v[c * 3 + 2], -v[c * 3 + 1]};
        V3 q = Norm(Cross(Sub(P[1], P[0]), Sub(P[2], P[0])));
        for (int c = 0; c < 3; ++c) {
            M.p.push_back(P[c].x); M.p.push_back(P[c].y); M.p.push_back(P[c].z);
            M.n.push_back(q.x); M.n.push_back(q.y); M.n.push_back(q.z);
        }
        M.m.push_back(0);
    };
    bool binary = false;
    if (b.size() >= 84) {
        uint32_t n = b[80] | b[81] << 8 | b[82] << 16 | (uint32_t)b[83] << 24;
        if ((uint64_t)n * 50 + 84 == b.size()) binary = true;
    }
    if (binary) {
        uint32_t n = b[80] | b[81] << 8 | b[82] << 16 | (uint32_t)b[83] << 24;
        for (uint32_t i = 0; i < n; ++i) {
            if (M.tris() >= kMaxTris) { M.truncated = true; break; }
            float v[9];
            memcpy(v, &b[84 + (size_t)i * 50 + 12], 36);
            add(v);
        }
    } else {
        b.push_back(0);
        const char* s = (const char*)b.data();
        float v[9];
        int k = 0;
        while ((s = strstr(s, "vertex")) != nullptr) {
            s += 6;
            char* e = nullptr;
            for (int c = 0; c < 3; ++c) { v[k * 3 + c] = strtof(s, &e); s = e; }
            if (++k == 3) {
                k = 0;
                if (M.tris() >= kMaxTris) { M.truncated = true; break; }
                add(v);
            }
        }
    }
    if (M.m.empty()) { err = "empty"; return false; }
    M.t.clear();
    Finish(M);
    return true;
}

// ---------------------------------------------------------------- renderer
struct Cam {
    V3 eye, r, u, f;
    float kx, ky, ox, oy, nearZ;
};
struct RV { float x, y, iz, a, b; };  // screen pos, 1/z, original barycentrics (a for vertex 1, b for vertex 2)

void Raster(const Model& M, const Cam& cam, int W, int y0, int y1, bool wire, float* depth, uint32_t* tid, float* ba, float* bb,
            float* edge) {
    const size_t nt = M.tris();
    for (size_t t = 0; t < nt; ++t) {
        const float* p = &M.p[t * 9];
        float cz[3], cxv[3], cyv[3];
        int behind = 0;
        for (int c = 0; c < 3; ++c) {
            V3 d = {p[c * 3] - cam.eye.x, p[c * 3 + 1] - cam.eye.y, p[c * 3 + 2] - cam.eye.z};
            cxv[c] = Dot(d, cam.r);
            cyv[c] = Dot(d, cam.u);
            cz[c] = Dot(d, cam.f);
            if (cz[c] < cam.nearZ) ++behind;
        }
        if (behind == 3) continue;
        // polygon in camera space with original barycentrics, clipped at the near plane
        struct CV { float x, y, z, a, b; };
        CV in[3] = {{cxv[0], cyv[0], cz[0], 0, 0}, {cxv[1], cyv[1], cz[1], 1, 0}, {cxv[2], cyv[2], cz[2], 0, 1}};
        CV poly[4];
        int np = 0;
        if (!behind) {
            for (int c = 0; c < 3; ++c) poly[np++] = in[c];
        } else {
            for (int c = 0; c < 3; ++c) {
                const CV& A = in[c];
                const CV& B = in[(c + 1) % 3];
                bool ain = A.z >= cam.nearZ, bin = B.z >= cam.nearZ;
                if (ain) poly[np++] = A;
                if (ain != bin) {
                    float s = (cam.nearZ - A.z) / (B.z - A.z);
                    poly[np++] = {A.x + (B.x - A.x) * s, A.y + (B.y - A.y) * s, cam.nearZ, A.a + (B.a - A.a) * s, A.b + (B.b - A.b) * s};
                }
            }
        }
        RV sv[4];
        for (int c = 0; c < np; ++c) {
            float iz = 1.f / poly[c].z;
            sv[c] = {cam.kx * poly[c].x * iz + cam.ox, -cam.ky * poly[c].y * iz + cam.oy, iz, poly[c].a * iz, poly[c].b * iz};
        }
        for (int fan = 1; fan + 1 < np; ++fan) {
            const RV& A = sv[0];
            const RV& B = sv[fan];
            const RV& C = sv[fan + 1];
            float area = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
            if (std::fabs(area) < 1e-12f) continue;
            float minx = std::min({A.x, B.x, C.x}), maxx = std::max({A.x, B.x, C.x});
            float miny = std::min({A.y, B.y, C.y}), maxy = std::max({A.y, B.y, C.y});
            int ix0 = std::max(0, (int)std::floor(minx)), ix1 = std::min(W - 1, (int)std::ceil(maxx));
            int iy0 = std::max(y0, (int)std::floor(miny)), iy1 = std::min(y1 - 1, (int)std::ceil(maxy));
            if (ix0 > ix1 || iy0 > iy1) continue;
            float inv = 1.f / area;
            // edge lengths for wireframe distance (only real triangle edges, not the near-plane cut)
            float lA = std::hypot(C.x - B.x, C.y - B.y), lB = std::hypot(A.x - C.x, A.y - C.y), lC = std::hypot(B.x - A.x, B.y - A.y);
            for (int y = iy0; y <= iy1; ++y) {
                float py = y + 0.5f;
                for (int x = ix0; x <= ix1; ++x) {
                    float px = x + 0.5f;
                    float w0 = ((B.x - px) * (C.y - py) - (B.y - py) * (C.x - px)) * inv;
                    float w1 = ((C.x - px) * (A.y - py) - (C.y - py) * (A.x - px)) * inv;
                    float w2 = 1.f - w0 - w1;
                    if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                    float iz = w0 * A.iz + w1 * B.iz + w2 * C.iz;
                    size_t o = (size_t)(y - y0) * W + x;
                    if (iz <= depth[o]) continue;
                    depth[o] = iz;
                    tid[o] = (uint32_t)t;
                    float zz = 1.f / iz;
                    ba[o] = (w0 * A.a + w1 * B.a + w2 * C.a) * zz;
                    bb[o] = (w0 * A.b + w1 * B.b + w2 * C.b) * zz;
                    if (wire) {
                        float dA = w0 * std::fabs(area) / std::max(lA, 1e-6f), dB = w1 * std::fabs(area) / std::max(lB, 1e-6f),
                              dC = w2 * std::fabs(area) / std::max(lC, 1e-6f);
                        float dm = std::min({dA, dB, dC});
                        edge[o] = dm;
                    }
                }
            }
        }
    }
}

inline void SampleTex(const Tex& t, float u, float v, float rgb[3]) {
    u -= std::floor(u);
    v -= std::floor(v);
    float fx = u * t.w - 0.5f, fy = v * t.h - 0.5f;
    int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
    float ax = fx - x0, ay = fy - y0;
    auto px = [&](int x, int y) {
        x = ((x % t.w) + t.w) % t.w;
        y = ((y % t.h) + t.h) % t.h;
        return t.px[(size_t)y * t.w + x];
    };
    uint32_t c00 = px(x0, y0), c10 = px(x0 + 1, y0), c01 = px(x0, y0 + 1), c11 = px(x0 + 1, y0 + 1);
    for (int k = 0; k < 3; ++k) {
        int sh = 16 - k * 8;  // r, g, b
        float a = ((c00 >> sh) & 255) * (1 - ax) + ((c10 >> sh) & 255) * ax;
        float b = ((c01 >> sh) & 255) * (1 - ax) + ((c11 >> sh) & 255) * ax;
        rgb[k] = (a * (1 - ay) + b * ay) / 255.f;
    }
}

void Shade(const Model& M, const Cam& cam, int W, int y0, int y1, int yOff, int H, double v0, double v1, bool transparent,
           bool wire, int ss, const float* depth, const uint32_t* tid, const float* ba, const float* bb, const float* edge, uint32_t* out) {
    const V3 L1 = Norm({-0.45f, 0.62f, -0.64f}), L2 = Norm({0.65f, 0.05f, -0.55f});
    const V3 Hh = Norm({L1.x, L1.y, L1.z - 1.f});
    const bool hasN = !M.n.empty(), hasT = !M.t.empty();
    for (int y = y0; y < y1; ++y) {
        // studio gradient in canvas space so tiles join seamlessly
        double cv = v0 + ((yOff + y) + 0.5) / H * (v1 - v0);
        float g = (float)std::max(0.0, std::min(1.0, cv));
        uint32_t bgR = (uint32_t)(0x4C + (0x22 - 0x4C) * g), bgG = (uint32_t)(0x4F + (0x23 - 0x4F) * g), bgB = (uint32_t)(0x57 + (0x27 - 0x57) * g);
        uint32_t bg = transparent ? 0u : (0xFF000000u | bgR << 16 | bgG << 8 | bgB);
        for (int x = 0; x < W; ++x) {
            size_t o = (size_t)(y - y0) * W + x;
            uint32_t* dst = &out[(size_t)y * W + x];
            if (depth[o] <= 0.f) { *dst = bg; continue; }
            uint32_t t = tid[o];
            float b1 = ba[o], b2 = bb[o], b0 = 1.f - b1 - b2;
            const float* p = &M.p[(size_t)t * 9];
            V3 N;
            if (hasN) {
                const float* n = &M.n[(size_t)t * 9];
                N = Norm({b0 * n[0] + b1 * n[3] + b2 * n[6], b0 * n[1] + b1 * n[4] + b2 * n[7], b0 * n[2] + b1 * n[5] + b2 * n[8]});
            } else {
                N = Norm(Cross({p[3] - p[0], p[4] - p[1], p[5] - p[2]}, {p[6] - p[0], p[7] - p[1], p[8] - p[2]}));
            }
            V3 Nc = {Dot(N, cam.r), Dot(N, cam.u), Dot(N, cam.f)};
            if (Nc.z > 0) Nc = {-Nc.x, -Nc.y, -Nc.z};  // two-sided
            const Mat& mt = M.mats[M.m[t] < M.mats.size() ? M.m[t] : 0];
            float col[3] = {mt.col[0], mt.col[1], mt.col[2]};
            if (hasT && mt.tex >= 0 && mt.tex < (int)M.texs.size()) {
                const float* uv = &M.t[(size_t)t * 6];
                float tc[3];
                SampleTex(M.texs[mt.tex], b0 * uv[0] + b1 * uv[2] + b2 * uv[4], b0 * uv[1] + b1 * uv[3] + b2 * uv[5], tc);
                for (int k = 0; k < 3; ++k) col[k] *= tc[k];
            }
            float d1 = std::max(0.f, Dot(Nc, L1)), d2 = std::max(0.f, Dot(Nc, L2));
            float rim = std::pow(1.f - std::fabs(Nc.z), 3.f) * 0.12f;
            float spec = std::pow(std::max(0.f, Dot(Nc, Hh)), 40.f) * 0.22f;
            float lum = 0.30f + 0.72f * d1 + 0.22f * d2;
            float rgb[3];
            for (int k = 0; k < 3; ++k) rgb[k] = col[k] * lum + spec + rim;
            if (wire && edge[o] < 0.9f * ss) {
                float a = 0.6f * (1.f - edge[o] / (0.9f * ss)) + 0.25f;
                for (int k = 0; k < 3; ++k) rgb[k] = rgb[k] * (1 - a) + 0.06f * a;
            }
            uint32_t r = (uint32_t)(std::min(1.f, std::max(0.f, rgb[0])) * 255.f + 0.5f);
            uint32_t gg = (uint32_t)(std::min(1.f, std::max(0.f, rgb[1])) * 255.f + 0.5f);
            uint32_t b = (uint32_t)(std::min(1.f, std::max(0.f, rgb[2])) * 255.f + 0.5f);
            *dst = 0xFF000000u | r << 16 | gg << 8 | b;
        }
    }
}

template <class F> void ParallelRows(int H, F&& fn) {
    int n = (int)std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
    n = std::max(1, std::min(n, H / 8));
    if (n <= 1) { fn(0, H); return; }
    std::vector<std::thread> th;
    for (int i = 0; i < n; ++i) {
        int a = H * i / n, b = H * (i + 1) / n;
        th.emplace_back([&fn, a, b] { fn(a, b); });
    }
    for (auto& t : th) t.join();
}

void RenderStrip(const Model& M, const View& v, int canvasW, int canvasH, double u0, double v0, double u1, double v1, int dw, int dh,
                 bool transparent, bool fast, uint32_t* out) {
    int ss = (!fast && (size_t)dw * dh <= 2500000) ? 2 : 1;
    int W = dw * ss, H = dh * ss;
    V3 c = {(M.lo[0] + M.hi[0]) / 2, (M.lo[1] + M.hi[1]) / 2, (M.lo[2] + M.hi[2]) / 2};
    float R = 0.5f * std::sqrt((M.hi[0] - M.lo[0]) * (M.hi[0] - M.lo[0]) + (M.hi[1] - M.lo[1]) * (M.hi[1] - M.lo[1]) +
                               (M.hi[2] - M.lo[2]) * (M.hi[2] - M.lo[2]));
    if (!(R > 1e-12f)) R = 1.f;
    const float fov = 35.f * 3.14159265f / 180.f, tanH = std::tan(fov / 2);
    const float A = (float)canvasW / std::max(1, canvasH);
    float fitHalf = std::atan(tanH * std::min(1.f, A));
    float dist = R / std::sin(fitHalf) * 0.95f / std::max(0.05f, v.zoom);
    float yaw = v.yaw * 3.14159265f / 180.f, pitch = std::max(-89.f, std::min(89.f, v.pitch)) * 3.14159265f / 180.f;
    Cam cam;
    cam.eye = {c.x + dist * std::cos(pitch) * std::sin(yaw), c.y + dist * std::sin(pitch), c.z + dist * std::cos(pitch) * std::cos(yaw)};
    cam.f = Norm(Sub(c, cam.eye));
    V3 r = Cross(cam.f, {0, 1, 0});
    cam.r = Dot(r, r) < 1e-10f ? V3{1, 0, 0} : Norm(r);
    cam.u = Cross(cam.r, cam.f);
    cam.nearZ = std::max(dist * 0.002f, (dist - R) * 0.5f);
    cam.kx = (float)(0.5 / (tanH * A) * W / (u1 - u0));
    cam.ox = (float)((0.5 - u0) * W / (u1 - u0));
    cam.ky = (float)(0.5 / tanH * H / (v1 - v0));
    cam.oy = (float)((0.5 - v0) * H / (v1 - v0));
    std::vector<uint32_t> big;
    uint32_t* target = out;
    if (ss > 1) { big.resize((size_t)W * H); target = big.data(); }
    const bool wire = v.wire;
    ParallelRows(H, [&](int a, int b) {
        size_t n = (size_t)(b - a) * W;
        std::vector<float> depth(n, 0.f), ba(n), bb(n), edge(wire ? n : 0, 1e9f);
        std::vector<uint32_t> tid(n);
        Raster(M, cam, W, a, b, wire, depth.data(), tid.data(), ba.data(), bb.data(), wire ? edge.data() : nullptr);
        Shade(M, cam, W, a, b, 0, H, v0, v1, transparent, wire, ss, depth.data(), tid.data(), ba.data(), bb.data(),
              wire ? edge.data() : nullptr, target);
    });
    if (ss > 1) {  // 2x2 box down-sample (premultiplied)
        for (int y = 0; y < dh; ++y)
            for (int x = 0; x < dw; ++x) {
                uint32_t s[4] = {big[(size_t)(2 * y) * W + 2 * x], big[(size_t)(2 * y) * W + 2 * x + 1], big[(size_t)(2 * y + 1) * W + 2 * x],
                                 big[(size_t)(2 * y + 1) * W + 2 * x + 1]};
                uint32_t r = 0;
                for (int sh = 0; sh < 32; sh += 8) {
                    uint32_t acc = 0;
                    for (int k = 0; k < 4; ++k) acc += (s[k] >> sh) & 255;
                    r |= ((acc + 2) / 4) << sh;
                }
                out[(size_t)y * dw + x] = r;
            }
    }
}
}  // namespace

bool IsModelExt(const std::string& e) { return e == ".fbx" || e == ".obj" || e == ".gltf" || e == ".glb" || e == ".stl"; }

bool Load(const std::string& path, Model& out, std::string& err, const FileReader& rd, const ImageDecoder& dec) {
    out = Model();
    std::string e = ExtOf(path);
    bool ok = false;
    if (e == ".fbx" || e == ".obj") { ok = LoadUfbx(path, out, err, rd, dec); out.format = e == ".fbx" ? "FBX" : "OBJ"; }
    else if (e == ".gltf" || e == ".glb") { ok = LoadGltf(path, out, err, rd, dec); out.format = e == ".glb" ? "GLB" : "glTF"; }
    else if (e == ".stl") { ok = LoadStl(path, out, err, rd); out.format = "STL"; }
    else err = "format";
    return ok;
}

void Render(const Model& m, const View& v, int canvasW, int canvasH, double u0, double v0, double u1, double v1, int dw, int dh,
            bool transparent, bool fast, std::vector<uint32_t>& out) {
    out.assign((size_t)std::max(0, dw) * std::max(0, dh), 0);
    if (dw <= 0 || dh <= 0 || m.tris() == 0 || u1 <= u0 || v1 <= v0) return;
    // tall outputs are rendered in strips so the working buffers stay small (printing can ask for 6000 px)
    const int maxRows = std::max(16, (int)(4000000 / std::max(1, dw)));
    for (int y = 0; y < dh; y += maxRows) {
        int h = std::min(maxRows, dh - y);
        double sv0 = v0 + (v1 - v0) * y / dh, sv1 = v0 + (v1 - v0) * (y + h) / dh;
        RenderStrip(m, v, canvasW, canvasH, u0, sv0, u1, sv1, dw, h, transparent, fast, &out[(size_t)y * dw]);
    }
}

}  // namespace m3d
