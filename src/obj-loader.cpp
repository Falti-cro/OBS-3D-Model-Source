#include "obj-loader.hpp"

#include <algorithm>
#include <cmath>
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
            for(size_t i=1;i+1<face.size();++i) {
                Vertex tri[3]={face[0],face[i],face[i+1]};
                const auto n=face_normal(tri[0],tri[1],tri[2]);
                for(Vertex &v:tri) {
                    const float nl=std::sqrt(v.normal[0]*v.normal[0]+v.normal[1]*v.normal[1]+v.normal[2]*v.normal[2]);
                    if(nl<1.0e-8f) v.normal=n;
                    mesh.vertices.push_back(v);
                }
            }
        }
    }
    if(mesh.vertices.empty()) { error="OBJ contains no renderable faces."; return false; }

    // Center and normalize the model so that an arbitrary OBJ starts at a useful size.
    std::array<float,3> lo=mesh.vertices.front().position, hi=lo;
    for(const Vertex &v:mesh.vertices) for(int k=0;k<3;++k) {
        lo[k]=std::min(lo[k],v.position[k]); hi[k]=std::max(hi[k],v.position[k]);
    }
    std::array<float,3> center{};
    float extent=0.0f;
    for(int k=0;k<3;++k) { center[k]=(lo[k]+hi[k])*0.5f; extent=std::max(extent,hi[k]-lo[k]); }
    const float normalize=(extent>1.0e-6f)?(2.0f/extent):1.0f;
    for(Vertex &v:mesh.vertices) for(int k=0;k<3;++k) v.position[k]=(v.position[k]-center[k])*normalize;
    return true;
}
}
