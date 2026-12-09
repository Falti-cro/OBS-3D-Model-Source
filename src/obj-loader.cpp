#include "obj-loader.hpp"

#include <obs-module.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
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
    auto exists_file = [](const std::filesystem::path &candidate, const char *reason) {
        std::error_code check_ec;
        const bool exists = std::filesystem::is_regular_file(candidate, check_ec) && !check_ec;

        return exists;
    };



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

    return fallback;
}

std::string mtl_map_filename(const std::string &value)
{
    std::istringstream input(value);
    std::vector<std::string> tokens; std::string token;
    while (input >> token) tokens.push_back(token);
    size_t i = 0;
    auto is_number = [](const std::string &v) { char *end = nullptr; std::strtof(v.c_str(), &end); return !v.empty() && end && *end == '\0'; };
    while (i < tokens.size() && !tokens[i].empty() && tokens[i][0] == '-') {
        const std::string option = tokens[i++]; int count = 0;
        if (option == "-s" || option == "-o" || option == "-t") { while (i < tokens.size() && count < 3 && is_number(tokens[i])) { ++i; ++count; } }
        else if (option == "-mm") { while (i < tokens.size() && count < 2 && is_number(tokens[i])) { ++i; ++count; } }
        else if (option == "-clamp" || option == "-blendu" || option == "-blendv" || option == "-cc" || option == "-texres" || option == "-bm" || option == "-boost" || option == "-imfchan" || option == "-type") { if (i < tokens.size()) ++i; }
        else { --i; break; }
    }
    if (i == 0) return value;
    std::string result; for (; i < tokens.size(); ++i) { if (!result.empty()) result += ' '; result += tokens[i]; }
    return result.empty() ? value : result;
}

void load_mtl(const std::filesystem::path &file, Mesh &mesh)
{

    std::error_code ec;
    const bool exists = std::filesystem::exists(file, ec);

    blog(LOG_INFO, "\n[3D Model Source] MTL LOAD START\n  File: %s\n  Exists: %s", file.string().c_str(), exists ? "yes" : "no");
    std::ifstream in(file);
    if (!in) {
        blog(LOG_WARNING, "\n[3D Model Source] MTL LOAD FAILED\n  Could not open: %s", file.string().c_str());
        return;
    }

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

        } else if (current && (tag == "Ka" || tag == "Kd" || tag == "Ks" || tag == "Ke")) {
            std::array<float, 3> *color = tag == "Ka" ? &current->ambient :
                                         tag == "Ks" ? &current->specular :
                                         tag == "Ke" ? &current->emissive : &current->diffuse;
            if (row >> (*color)[0] >> (*color)[1] >> (*color)[2]) {
                if (tag == "Ka") current->has_ambient = true;
                else if (tag == "Ks") current->has_specular = true;
                else if (tag == "Ke") current->has_emissive = true;

            } else {

            }
        } else if (current && tag == "Ns") {
            if (row >> current->shininess) {
                current->shininess = std::max(0.0f, current->shininess);
                current->has_shininess = true;

            }
        } else if (current && tag == "Ni") {
            if (row >> current->optical_density) {
                current->optical_density = std::max(1.0f, current->optical_density);
                current->has_optical_density = true;

            }
        } else if (current && tag == "illum") {
            if (row >> current->illumination_model) {
                current->illumination_model = std::clamp(current->illumination_model, 0, 10);

            }
        } else if (current && tag == "Pm") {
            row >> current->metallic;

        } else if (current && tag == "Pr") {
            row >> current->roughness;
            current->has_roughness = true;

        } else if (current && tag == "d") {
            row >> current->opacity;

        } else if (current && tag == "Tr") {
            float transparency = 0.0f;
            row >> transparency;
            current->opacity = 1.0f - transparency;

        } else if (current && (tag == "map_Kd" || tag == "map_Pm" || tag == "map_Pr" || tag == "norm" || tag == "map_Bump" || tag == "bump")) {
            std::string value; std::getline(row >> std::ws, value);
            value = mtl_map_filename(value);
            if (!value.empty()) {
                const std::string resolved = resolve_texture_path(file, value).string(); ++parsed_maps;
                if (tag == "map_Kd") current->diffuse_map = resolved;
                else if (tag == "map_Pm") current->metallic_map = resolved;
                else if (tag == "map_Pr") current->roughness_map = resolved;
                else current->normal_map = resolved;
            }
        } else if (tag.rfind("map_", 0) == 0 || tag == "disp" || tag == "decal" || tag == "refl" || tag == "map_d") {
            std::string value; std::getline(row >> std::ws, value);        } else {

        }
    }

    blog(LOG_INFO, "\n[3D Model Source] MTL MATERIAL SUMMARY\n  File: %s\n  Materials parsed: %zu\n  Texture maps parsed: %zu",
         file.string().c_str(), parsed_materials, parsed_maps);
    for (const auto &m : mesh.materials) {
        blog(LOG_INFO, "\n[3D Model Source] MTL MATERIAL VALUES\n  Name: %s\n  Ka present: %s value=(%.3f, %.3f, %.3f)\n  Kd=(%.3f, %.3f, %.3f)\n  Ks present: %s value=(%.3f, %.3f, %.3f)\n  Ns present: %s value=%.2f\n  Pm=%.3f\n  Pr present: %s value=%.3f\n  illum=%d\n  Opacity=%.3f",
             m.name.c_str(), m.has_ambient ? "yes" : "no",
             m.ambient[0], m.ambient[1], m.ambient[2],
             m.diffuse[0], m.diffuse[1], m.diffuse[2],
             m.has_specular ? "yes" : "no",
             m.specular[0], m.specular[1], m.specular[2],
             m.has_shininess ? "yes" : "no", m.shininess,
             m.metallic, m.has_roughness ? "yes" : "no",
             m.roughness, m.illumination_model, m.opacity);
    }

}
}

bool load(const std::string &path, Mesh &mesh, std::string &error)
{


    std::error_code file_ec;
    const bool file_exists = std::filesystem::is_regular_file(path, file_ec);
    const auto file_size = file_exists ? std::filesystem::file_size(path, file_ec) : 0;

    blog(LOG_INFO, "\n[3D Model Source] OBJ LOAD START\n  File: %s\n  Exists: %s\n  Size: %llu bytes", path.c_str(), file_exists ? "yes" : "no", static_cast<unsigned long long>(file_size));
    std::ifstream in(path);
    if (!in) {
        error = "Cannot open OBJ file: " + path;
        blog(LOG_ERROR, "\n[3D Model Source] OBJ LOAD FAILED\n  %s", error.c_str());
        return false;
    }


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
    size_t normal_references = 0, resolved_normal_references = 0;
    size_t invalid_normal_references = 0, generated_face_normals = 0;
    size_t triangle_count = 0;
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
                if (ref.n) {
                    ++normal_references;
                    if (resolve_index(ref.n, normals, ni)) {
                        v.normal = normals[ni];
                        ++resolved_normal_references;
                    } else {
                        ++invalid_normal_references;
                    }
                }
                face.push_back(v);
            }
            if (face.size()<3) { error = "Face has fewer than three vertices at line " + std::to_string(line_no); return false; }
            Submesh &submesh = get_submesh(active_material);
            for(size_t i=1;i+1<face.size();++i) {
                ++triangle_count;
                Vertex tri[3]={face[0],face[i],face[i+1]};
                const auto n=face_normal(tri[0],tri[1],tri[2]);
                for(Vertex &v:tri) {
                    const float nl=std::sqrt(v.normal[0]*v.normal[0]+v.normal[1]*v.normal[1]+v.normal[2]*v.normal[2]);
                    if(nl<1.0e-8f) {
                        v.normal=n;
                        ++generated_face_normals;
                    }
                    submesh.vertices.push_back(v);
                    mesh.vertices.push_back(v);
                }
            }
        }
    }
    if (in.bad()) {
        error = "I/O error while reading OBJ file: " + path;

        return false;
    }
    if(mesh.vertices.empty()) {
        error="OBJ contains no renderable faces.";
        blog(LOG_ERROR, "\n[3D Model Source] OBJ LOAD FAILED\n  %s", error.c_str());
        return false;
    }
    blog(LOG_INFO, "\n[3D Model Source] OBJ GEOMETRY SUMMARY\n  Positions: %zu\n  Source normals: %zu\n  UV coordinates: %zu\n  Faces: %zu\n  Triangles: %zu\n  usemtl statements: %zu\n  Normal refs: %zu (resolved %zu, invalid %zu)\n  Generated face normals: %zu\n  Expanded vertices: %zu\n  Submeshes: %zu", positions.size(), normals.size(), texcoords.size(), face_count, triangle_count, usemtl_count, normal_references, resolved_normal_references, invalid_normal_references, generated_face_normals, mesh.vertices.size(), mesh.submeshes.size());


    const std::filesystem::path obj_file(path);

    if (!mesh.material_library.empty()) {
        std::filesystem::path mtl_file(mesh.material_library);
        if (mtl_file.is_relative()) mtl_file = obj_file.parent_path() / mtl_file;
        mtl_file = mtl_file.lexically_normal();

        load_mtl(mtl_file, mesh);
    } else {

    }

    for (const auto &submesh : mesh.submeshes) {
        bool matched = false;
        for (const auto &material : mesh.materials)
            if (material.name == submesh.material_name) { matched = true; break; }
        blog(matched ? LOG_INFO : LOG_WARNING, "\n[3D Model Source] OBJ SUBMESH MATERIAL\n  usemtl: %s\n  Vertices: %zu\n  Matching MTL material: %s", submesh.material_name.empty() ? "(default)" : submesh.material_name.c_str(), submesh.vertices.size(), matched ? "yes" : "NO - fallback material");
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
    blog(LOG_INFO, "\n[3D Model Source] OBJ NORMALIZATION\n  Bounds: min=(%.5f, %.5f, %.5f) max=(%.5f, %.5f, %.5f)\n  Center: (%.5f, %.5f, %.5f)\n  Extent: %.5f\n  Applied scale: %.5f", lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], center[0], center[1], center[2], extent, normalize);
    for(Vertex &v:mesh.vertices) for(int k=0;k<3;++k) v.position[k]=(v.position[k]-center[k])*normalize;
    for(Submesh &submesh:mesh.submeshes)
        for(Vertex &v:submesh.vertices)
            for(int k=0;k<3;++k) v.position[k]=(v.position[k]-center[k])*normalize;

    blog(LOG_INFO, "\n[3D Model Source] OBJ LOAD COMPLETE\n  File: %s\n  Materials: %zu\n  Submeshes: %zu\n  Render vertices: %zu", path.c_str(), mesh.materials.size(), mesh.submeshes.size(), mesh.vertices.size());

    return true;
}
}
