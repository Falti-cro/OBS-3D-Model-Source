#include "obj-loader.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace obj {
namespace {
struct Ref { int p = 0, t = 0, n = 0; };

bool parse_ref(const std::string &token, Ref &r)
{
    std::stringstream ss(token);
    std::string part;
    if (!std::getline(ss, part, '/')) return false;
    try { r.p = std::stoi(part); } catch (...) { return false; }
    if (std::getline(ss, part, '/')) {
        if (!part.empty()) { try { r.t = std::stoi(part); } catch (...) { return false; } }
        if (std::getline(ss, part, '/')) {
            if (!part.empty()) { try { r.n = std::stoi(part); } catch (...) { return false; } }
        }
    }
    return r.p != 0;
}

template<typename T>
bool resolve_index(int index, const std::vector<T> &values, size_t &out)
{
    const long long i = index > 0 ? static_cast<long long>(index) - 1
                                  : static_cast<long long>(values.size()) + index;
    if (i < 0 || static_cast<size_t>(i) >= values.size()) return false;
    out = static_cast<size_t>(i);
    return true;
}

std::array<float, 3> face_normal(const Vertex &a, const Vertex &b, const Vertex &c)
{
    const float ux=b.position[0]-a.position[0], uy=b.position[1]-a.position[1], uz=b.position[2]-a.position[2];
    const float vx=c.position[0]-a.position[0], vy=c.position[1]-a.position[1], vz=c.position[2]-a.position[2];
    std::array<float,3> n{uy*vz-uz*vy, uz*vx-ux*vz, ux*vy-uy*vx};
    const float len=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
    if (len>1.0e-8f) for(float &v:n) v/=len;
    else n={0.0f,0.0f,1.0f};
    return n;
}

std::filesystem::path resolve_texture_path(const std::filesystem::path &mtl_file,
                                                     const std::string &value)
{
    const std::filesystem::path source(value);
    std::error_code ec;

    // First honor the path exactly as authored if it exists.
    if (std::filesystem::exists(source, ec) && !ec)
        return source.lexically_normal();

    // Relative MTL paths are relative to the MTL file's directory.
    if (source.is_relative()) {
        ec.clear();
        const auto beside_mtl = (mtl_file.parent_path() / source).lexically_normal();
        if (std::filesystem::exists(beside_mtl, ec) && !ec)
            return beside_mtl;
    }

    // Assets are often moved together while MTL files retain the creator's
    // absolute Windows path. In that case, search the package's conventional
    // local texture locations by filename.
    const auto filename = source.filename();
    if (!filename.empty()) {
        const auto beside_mtl = (mtl_file.parent_path() / filename).lexically_normal();
        ec.clear();
        if (std::filesystem::exists(beside_mtl, ec) && !ec)
            return beside_mtl;

        const auto in_textures = (mtl_file.parent_path() / "textures" / filename).lexically_normal();
        ec.clear();
        if (std::filesystem::exists(in_textures, ec) && !ec)
            return in_textures;
    }

    // Keep the original/resolved candidate so the renderer's warning names
    // the path it attempted to open.
    return source.is_absolute() ? source.lexically_normal()
                                : (mtl_file.parent_path() / source).lexically_normal();
}

void load_mtl(const std::filesystem::path &file, Mesh &mesh)
{
    std::ifstream in(file);
    if (!in) return;
    Material *current = nullptr;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        std::string tag;
        row >> tag;
        if (tag.empty() || tag[0] == '#') continue;
        if (tag == "newmtl") {
            std::string name;
            std::getline(row >> std::ws, name);
            mesh.materials.push_back({});
            current = &mesh.materials.back();
            current->name = name;
        } else if (current && tag == "Kd") {
            row >> current->diffuse[0] >> current->diffuse[1] >> current->diffuse[2];
        } else if (current && tag == "Pm") {
            row >> current->metallic;
        } else if (current && tag == "Pr") {
            row >> current->roughness;
        } else if (current && tag == "d") {
            row >> current->opacity;
        } else if (current && tag == "Tr") {
            float transparency = 0.0f;
            row >> transparency;
            current->opacity = 1.0f - transparency;
        } else if (current && (tag == "map_Kd" || tag == "map_Pm" || tag == "map_Pr")) {
            // Supports plain Wavefront/PBR map paths, including spaces.
            // Advanced map options (such as -s/-o) are not interpreted.
            std::string value;
            std::getline(row >> std::ws, value);
            if (!value.empty()) {
                const std::string resolved = resolve_texture_path(file, value).string();
                if (tag == "map_Kd") current->diffuse_map = resolved;
                else if (tag == "map_Pm") current->metallic_map = resolved;
                else current->roughness_map = resolved;
            }
        }
    }
}
}

bool load(const std::string &path, Mesh &mesh, std::string &error)
{
    std::ifstream in(path);
    if (!in) { error = "Cannot open OBJ file: " + path; return false; }

    std::vector<std::array<float, 3>> positions, normals;
    std::vector<std::array<float, 2>> texcoords;
    mesh = {};
    std::string active_material;
    std::unordered_map<std::string, size_t> submesh_indices;
    auto get_submesh = [&](const std::string &name) -> Submesh & {
        auto it = submesh_indices.find(name);
        if (it == submesh_indices.end()) {
            const size_t index = mesh.submeshes.size();
            submesh_indices.emplace(name, index);
            mesh.submeshes.push_back({});
            mesh.submeshes.back().material_name = name;
            return mesh.submeshes.back();
        }
        return mesh.submeshes[it->second];
    };

    std::string line;
    size_t line_no = 0;
    while (std::getline(in, line)) {
        ++line_no;
        std::istringstream row(line);
        std::string tag;
        row >> tag;
        if (tag.empty() || tag[0] == '#') continue;
        if (tag == "v") {
            std::array<float, 3> v{};
            if (!(row >> v[0] >> v[1] >> v[2])) { error = "Invalid vertex at line " + std::to_string(line_no); return false; }
            positions.push_back(v);
        } else if (tag == "vn") {
            std::array<float, 3> n{};
            if (!(row >> n[0] >> n[1] >> n[2])) { error = "Invalid normal at line " + std::to_string(line_no); return false; }
            normals.push_back(n);
        } else if (tag == "vt") {
            std::array<float, 2> uv{};
            if (!(row >> uv[0] >> uv[1])) { error = "Invalid texture coordinate at line " + std::to_string(line_no); return false; }
            texcoords.push_back(uv);
        } else if (tag == "mtllib") {
            std::getline(row >> std::ws, mesh.material_library);
        } else if (tag == "usemtl") {
            std::getline(row >> std::ws, active_material);
        } else if (tag == "f") {
            std::vector<Vertex> face;
            std::string item;
            while (row >> item) {
                Ref ref;
                size_t pi=0, ti=0, ni=0;
                if (!parse_ref(item, ref) || !resolve_index(ref.p, positions, pi)) {
                    error = "Invalid face index at line " + std::to_string(line_no); return false;
                }
                Vertex v{};
                v.position=positions[pi];
                if (ref.t && resolve_index(ref.t, texcoords, ti)) v.uv=texcoords[ti];
                if (ref.n && resolve_index(ref.n, normals, ni)) v.normal=normals[ni];
                face.push_back(v);
            }
            if (face.size()<3) { error = "Face has fewer than three vertices at line " + std::to_string(line_no); return false; }
            Submesh &submesh = get_submesh(active_material);
            for(size_t i=1;i+1<face.size();++i) {
                Vertex tri[3]={face[0],face[i],face[i+1]};
                const auto n=face_normal(tri[0],tri[1],tri[2]);
                for(Vertex &v:tri) {
                    const float nl=std::sqrt(v.normal[0]*v.normal[0]+v.normal[1]*v.normal[1]+v.normal[2]*v.normal[2]);
                    if(nl<1.0e-8f) v.normal=n;
                    submesh.vertices.push_back(v);
                    mesh.vertices.push_back(v);
                }
            }
        }
    }
    if(mesh.vertices.empty()) { error="OBJ contains no renderable faces."; return false; }

    const std::filesystem::path obj_file(path);
    if (!mesh.material_library.empty()) {
        std::filesystem::path mtl_file(mesh.material_library);
        if (mtl_file.is_relative()) mtl_file = obj_file.parent_path() / mtl_file;
        load_mtl(mtl_file.lexically_normal(), mesh);
    }

    // Center and normalize all submeshes using the same model bounds.
    std::array<float,3> lo=mesh.vertices.front().position, hi=lo;
    for(const Vertex &v:mesh.vertices) for(int k=0;k<3;++k) {
        lo[k]=std::min(lo[k],v.position[k]); hi[k]=std::max(hi[k],v.position[k]);
    }
    std::array<float,3> center{};
    float extent=0.0f;
    for(int k=0;k<3;++k) { center[k]=(lo[k]+hi[k])*0.5f; extent=std::max(extent,hi[k]-lo[k]); }
    const float normalize=(extent>1.0e-6f)?(2.0f/extent):1.0f;
    for(Vertex &v:mesh.vertices) for(int k=0;k<3;++k) v.position[k]=(v.position[k]-center[k])*normalize;
    for(Submesh &submesh:mesh.submeshes)
        for(Vertex &v:submesh.vertices)
            for(int k=0;k<3;++k) v.position[k]=(v.position[k]-center[k])*normalize;
    return true;
}
}
