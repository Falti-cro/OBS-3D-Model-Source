#include "obj-loader.hpp"

#include <obs-module.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

// Plugin logging is intentionally disabled for normal OBS sessions.
#define blog(...) do { if (false) blog(__VA_ARGS__); } while (0)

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
    auto exists_file = [](const std::filesystem::path &candidate, const char *reason) {
        std::error_code check_ec;
        const bool exists = std::filesystem::is_regular_file(candidate, check_ec) && !check_ec;
        blog(LOG_INFO, "[3D Model Source][TEXTURE PATH] candidate reason='%s' path='%s' result=%s%s",
             reason, candidate.string().c_str(), exists ? "FOUND" : "not found",
             check_ec ? check_ec.message().c_str() : "");
        return exists;
    };

    blog(LOG_INFO, "[3D Model Source][TEXTURE PATH] MTL='%s' raw-map-value='%s' parsed-source='%s' absolute=%s",
         mtl_file.string().c_str(), value.c_str(), source.string().c_str(),
         source.is_absolute() ? "yes" : "no");

    if (exists_file(source, "as-authored"))
        return source.lexically_normal();

    if (source.is_relative()) {
        const auto beside_mtl = (mtl_file.parent_path() / source).lexically_normal();
        if (exists_file(beside_mtl, "relative-to-mtl"))
            return beside_mtl;
    }

    const auto filename = source.filename();
    if (!filename.empty()) {
        const auto beside_mtl = (mtl_file.parent_path() / filename).lexically_normal();
        if (exists_file(beside_mtl, "basename-beside-mtl"))
            return beside_mtl;

        const auto in_textures = (mtl_file.parent_path() / "textures" / filename).lexically_normal();
        if (exists_file(in_textures, "basename-in-textures-folder"))
            return in_textures;
    }

    const auto fallback = source.is_absolute() ? source.lexically_normal()
                                                : (mtl_file.parent_path() / source).lexically_normal();
    blog(LOG_WARNING, "[3D Model Source][TEXTURE PATH] NO MATCH. Returning fallback candidate='%s'.",
         fallback.string().c_str());
    return fallback;
}

void load_mtl(const std::filesystem::path &file, Mesh &mesh)
{
    blog(LOG_INFO, "[3D Model Source][MTL] Opening material library: '%s'.", file.string().c_str());
    std::error_code ec;
    const bool exists = std::filesystem::exists(file, ec);
    blog(LOG_INFO, "[3D Model Source][MTL] File existence: %s%s.",
         exists ? "YES" : "NO", ec ? ec.message().c_str() : "");
    std::ifstream in(file);
    if (!in) {
        blog(LOG_ERROR, "[3D Model Source][MTL] FAILED TO OPEN '%s'. Check mtllib name, spaces, path and permissions.",
             file.string().c_str());
        return;
    }
    blog(LOG_INFO, "[3D Model Source][MTL] File opened successfully.");
    Material *current = nullptr;
    std::string line;
    size_t line_no = 0;
    size_t parsed_materials = 0;
    size_t parsed_maps = 0;
    while (std::getline(in, line)) {
        ++line_no;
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
            ++parsed_materials;
            blog(LOG_INFO, "[3D Model Source][MTL] line=%zu NEW MATERIAL name='%s'.",
                 line_no, name.c_str());
        } else if (current && (tag == "Ka" || tag == "Kd" || tag == "Ks" || tag == "Ke")) {
            std::array<float, 3> *color = tag == "Ka" ? &current->ambient :
                                         tag == "Ks" ? &current->specular :
                                         tag == "Ke" ? &current->emissive : &current->diffuse;
            if (row >> (*color)[0] >> (*color)[1] >> (*color)[2]) {
                if (tag == "Ka") current->has_ambient = true;
                else if (tag == "Ks") current->has_specular = true;
                else if (tag == "Ke") current->has_emissive = true;
                blog(LOG_INFO, "[3D Model Source][MTL] line=%zu material='%s' %s=(%.5f,%.5f,%.5f).",
                     line_no, current->name.c_str(), tag.c_str(), (*color)[0], (*color)[1], (*color)[2]);
            } else {
                blog(LOG_WARNING, "[3D Model Source][MTL] line=%zu material='%s' invalid %s color.",
                     line_no, current->name.c_str(), tag.c_str());
            }
        } else if (current && tag == "Ns") {
            if (row >> current->shininess) {
                current->shininess = std::max(0.0f, current->shininess);
                current->has_shininess = true;
                blog(LOG_INFO, "[3D Model Source][MTL] line=%zu material='%s' Ns shininess=%.5f.",
                     line_no, current->name.c_str(), current->shininess);
            }
        } else if (current && tag == "Ni") {
            if (row >> current->optical_density) {
                current->optical_density = std::max(1.0f, current->optical_density);
                current->has_optical_density = true;
                blog(LOG_INFO, "[3D Model Source][MTL] line=%zu material='%s' Ni optical_density=%.5f.",
                     line_no, current->name.c_str(), current->optical_density);
            }
        } else if (current && tag == "illum") {
            if (row >> current->illumination_model) {
                current->illumination_model = std::clamp(current->illumination_model, 0, 10);
                blog(LOG_INFO, "[3D Model Source][MTL] line=%zu material='%s' illum model=%d.",
                     line_no, current->name.c_str(), current->illumination_model);
            }
        } else if (current && tag == "Pm") {
            row >> current->metallic;
            blog(LOG_INFO, "[3D Model Source][MTL] line=%zu material='%s' Pm metallic=%.5f.",
                 line_no, current->name.c_str(), current->metallic);
        } else if (current && tag == "Pr") {
            row >> current->roughness;
            current->has_roughness = true;
            blog(LOG_INFO, "[3D Model Source][MTL] line=%zu material='%s' Pr roughness=%.5f.",
                 line_no, current->name.c_str(), current->roughness);
        } else if (current && tag == "d") {
            row >> current->opacity;
            blog(LOG_INFO, "[3D Model Source][MTL] line=%zu material='%s' opacity(d)=%.5f.",
                 line_no, current->name.c_str(), current->opacity);
        } else if (current && tag == "Tr") {
            float transparency = 0.0f;
            row >> transparency;
            current->opacity = 1.0f - transparency;
            blog(LOG_INFO, "[3D Model Source][MTL] line=%zu material='%s' transparency(Tr)=%.5f => opacity=%.5f.",
                 line_no, current->name.c_str(), transparency, current->opacity);
        } else if (current && (tag == "map_Kd" || tag == "map_Pm" || tag == "map_Pr")) {
            std::string value;
            std::getline(row >> std::ws, value);
            blog(LOG_INFO, "[3D Model Source][MTL] line=%zu material='%s' directive='%s' raw='%s'.",
                 line_no, current->name.c_str(), tag.c_str(), value.c_str());
            if (!value.empty()) {
                const std::string resolved = resolve_texture_path(file, value).string();
                ++parsed_maps;
                if (tag == "map_Kd") current->diffuse_map = resolved;
                else if (tag == "map_Pm") current->metallic_map = resolved;
                else current->roughness_map = resolved;
                blog(LOG_INFO, "[3D Model Source][MTL] line=%zu material='%s' %s resolved='%s'.",
                     line_no, current->name.c_str(), tag.c_str(), resolved.c_str());
            } else {
                blog(LOG_WARNING, "[3D Model Source][MTL] line=%zu material='%s' directive='%s' has EMPTY filename.",
                     line_no, current->name.c_str(), tag.c_str());
            }
        } else if (tag.rfind("map_", 0) == 0 || tag == "bump" || tag == "map_Bump" ||
                   tag == "norm" || tag == "disp" || tag == "decal" || tag == "refl" || tag == "map_d") {
            std::string value;
            std::getline(row >> std::ws, value);
            blog(LOG_WARNING, "[3D Model Source][MTL] line=%zu material='%s' UNSUPPORTED TEXTURE DIRECTIVE '%s' raw='%s'.",
                 line_no, current ? current->name.c_str() : "(before newmtl)", tag.c_str(), value.c_str());
        } else {
            blog(LOG_INFO, "[3D Model Source][MTL] line=%zu material='%s' unhandled directive='%s'.",
                 line_no, current ? current->name.c_str() : "(none)", tag.c_str());
        }
    }
    blog(LOG_INFO, "[3D Model Source][MTL] Finished '%s': materials=%zu, supported_texture_maps=%zu, stream_error=%s.",
         file.string().c_str(), parsed_materials, parsed_maps, in.bad() ? "YES" : "no");
}
}

bool load(const std::string &path, Mesh &mesh, std::string &error)
{
    blog(LOG_INFO, "[3D Model Source][OBJ] ===== BEGIN OBJ LOAD =====");
    blog(LOG_INFO, "[3D Model Source][OBJ] Opening file='%s'.", path.c_str());
    std::error_code file_ec;
    const bool file_exists = std::filesystem::is_regular_file(path, file_ec);
    const auto file_size = file_exists ? std::filesystem::file_size(path, file_ec) : 0;
    blog(LOG_INFO, "[3D Model Source][OBJ] File check: exists=%s size=%llu bytes%s.",
         file_exists ? "YES" : "NO",
         static_cast<unsigned long long>(file_size),
         file_ec ? file_ec.message().c_str() : "");
    std::ifstream in(path);
    if (!in) {
        error = "Cannot open OBJ file: " + path;
        blog(LOG_ERROR, "[3D Model Source][OBJ] OPEN FAILED: '%s'.", path.c_str());
        return false;
    }
    blog(LOG_INFO, "[3D Model Source][OBJ] File opened successfully; parsing begins.");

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
    size_t face_count = 0;
    size_t usemtl_count = 0;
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
            ++usemtl_count;
            blog(LOG_INFO, "[3D Model Source][OBJ] line=%zu usemtl='%s'.",
                 line_no, active_material.c_str());
        } else if (tag == "f") {
            ++face_count;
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
    if (in.bad()) {
        error = "I/O error while reading OBJ file: " + path;
        blog(LOG_ERROR, "[3D Model Source][OBJ] READ ERROR after line=%zu.", line_no);
        return false;
    }
    if(mesh.vertices.empty()) {
        error="OBJ contains no renderable faces.";
        blog(LOG_ERROR, "[3D Model Source][OBJ] Parse finished but no renderable faces were found (lines=%zu, positions=%zu, normals=%zu, texcoords=%zu).",
             line_no, positions.size(), normals.size(), texcoords.size());
        return false;
    }
    blog(LOG_INFO, "[3D Model Source][OBJ] Parse summary: lines=%zu positions=%zu texcoords=%zu normals=%zu faces=%zu usemtl=%zu triangle_vertices=%zu.",
         line_no, positions.size(), texcoords.size(), normals.size(), face_count,
         usemtl_count, mesh.vertices.size());

    const std::filesystem::path obj_file(path);
    blog(LOG_INFO, "[3D Model Source][OBJ] Parsed mtllib='%s'.", mesh.material_library.c_str());
    if (!mesh.material_library.empty()) {
        std::filesystem::path mtl_file(mesh.material_library);
        if (mtl_file.is_relative()) mtl_file = obj_file.parent_path() / mtl_file;
        mtl_file = mtl_file.lexically_normal();
        blog(LOG_INFO, "[3D Model Source][OBJ] OBJ directory='%s'; resolved MTL='%s'.",
             obj_file.parent_path().string().c_str(), mtl_file.string().c_str());
        load_mtl(mtl_file, mesh);
    } else {
        blog(LOG_WARNING, "[3D Model Source][OBJ] NO mtllib directive found. Material library will not be loaded.");
    }
    blog(LOG_INFO, "[3D Model Source][OBJ] Material library summary: parsed_materials=%zu, submeshes=%zu.",
         mesh.materials.size(), mesh.submeshes.size());
    for (const auto &submesh : mesh.submeshes) {
        bool matched = false;
        for (const auto &material : mesh.materials)
            if (material.name == submesh.material_name) { matched = true; break; }
        blog(matched ? LOG_INFO : LOG_WARNING,
             "[3D Model Source][OBJ] usemtl='%s' => %s in loaded MTL.",
             submesh.material_name.c_str(), matched ? "MATCHED" : "NO MATCH");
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
    blog(LOG_INFO, "[3D Model Source][OBJ] Normalization: bounds min=(%.6f,%.6f,%.6f) max=(%.6f,%.6f,%.6f), center=(%.6f,%.6f,%.6f), max_extent=%.6f, factor=%.6f.",
         lo[0], lo[1], lo[2], hi[0], hi[1], hi[2],
         center[0], center[1], center[2], extent, normalize);
    blog(LOG_INFO, "[3D Model Source][OBJ] ===== OBJ LOAD COMPLETE =====");
    return true;
}
}
