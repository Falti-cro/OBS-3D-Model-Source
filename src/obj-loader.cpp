#include "obj-loader.hpp"

#include <fstream>
#include <sstream>
#include <string>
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
}

bool load(const std::string &path, Mesh &mesh, std::string &error)
{
    std::ifstream in(path);
    if (!in) { error = "Cannot open OBJ file: " + path; return false; }

    std::vector<std::array<float, 3>> positions, normals;
    std::vector<std::array<float, 2>> texcoords;
    mesh = {};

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
            if (!(row >> v[0] >> v[1] >> v[2])) {
                error = "Invalid vertex at line " + std::to_string(line_no); return false;
            }
            positions.push_back(v);
        } else if (tag == "vn") {
            std::array<float, 3> n{};
            if (!(row >> n[0] >> n[1] >> n[2])) {
                error = "Invalid normal at line " + std::to_string(line_no); return false;
            }
            normals.push_back(n);
        } else if (tag == "vt") {
            std::array<float, 2> uv{};
            if (!(row >> uv[0] >> uv[1])) {
                error = "Invalid texture coordinate at line " + std::to_string(line_no); return false;
            }
            texcoords.push_back(uv);
        } else if (tag == "mtllib") {
            std::getline(row >> std::ws, mesh.material_library);
        } else if (tag == "f") {
            std::vector<Vertex> face;
            std::string item;
            while (row >> item) {
                Ref ref;
                size_t pi = 0, ti = 0, ni = 0;
                if (!parse_ref(item, ref) || !resolve_index(ref.p, positions, pi)) {
                    error = "Invalid face index at line " + std::to_string(line_no); return false;
                }
                Vertex v{};
                v.position = positions[pi];
                if (ref.t && resolve_index(ref.t, texcoords, ti)) v.uv = texcoords[ti];
                if (ref.n && resolve_index(ref.n, normals, ni)) v.normal = normals[ni];
                face.push_back(v);
            }
            if (face.size() < 3) {
                error = "Face has fewer than three vertices at line " + std::to_string(line_no); return false;
            }
            // Fan triangulation supports convex polygons and standard triangle meshes.
            for (size_t i = 1; i + 1 < face.size(); ++i) {
                mesh.vertices.push_back(face[0]);
                mesh.vertices.push_back(face[i]);
                mesh.vertices.push_back(face[i + 1]);
            }
        }
    }
    if (mesh.vertices.empty()) { error = "OBJ contains no renderable faces."; return false; }
    return true;
}
}
