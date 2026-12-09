#pragma once
#include <array>
#include <string>
#include <vector>

namespace obj {
struct Vertex {
    std::array<float, 3> position{};
    std::array<float, 3> normal{};
    std::array<float, 2> uv{};
};
struct Material {
    std::string name;
    std::string diffuse_map;
    std::string normal_map;
    std::string metallic_map;
    std::string roughness_map;
    std::array<float, 3> ambient{0.0f, 0.0f, 0.0f};
    std::array<float, 3> diffuse{1.0f, 1.0f, 1.0f};
    std::array<float, 3> specular{0.0f, 0.0f, 0.0f};
    std::array<float, 3> emissive{0.0f, 0.0f, 0.0f};
    float shininess = 0.0f;
    float optical_density = 1.0f;
    int illumination_model = 2;
    bool has_ambient = false, has_specular = false, has_emissive = false;
    bool has_shininess = false, has_optical_density = false, has_roughness = false;
    float metallic = 0.0f;
    float roughness = 0.5f;
    float opacity = 1.0f;
};
struct Submesh {
    std::string material_name;
    std::vector<Vertex> vertices;
};
struct Mesh {
    std::vector<Vertex> vertices; // retained for compatibility/diagnostics
    std::string material_library;
    std::vector<Material> materials;
    std::vector<Submesh> submeshes;
};
bool load(const std::string &path, Mesh &mesh, std::string &error);
}
