#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace obj {
struct Vertex {
    std::array<float, 3> position{};
    std::array<float, 3> normal{};
    std::array<float, 2> uv{};
};
struct Mesh {
    std::vector<Vertex> vertices;
    std::string material_library;
};
bool load(const std::string &path, Mesh &mesh, std::string &error);
}
