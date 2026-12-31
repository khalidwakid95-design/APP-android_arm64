#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ld {

struct Vertex {
    float pos[3];
    float normal[3];
    float uv[2];
    float color[4];
};

struct SubmeshData {
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    uint32_t materialIndex = 0;
};

struct MaterialData {
    float baseColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    float roughness = 0.55f;
    float metallic = 0.0f;
    float emissive[3] = {0.0f, 0.0f, 0.0f};
    // 0 = no texture, otherwise 1-based index into ModelData::textures.
    uint32_t textureIndex = 0;
};

struct TextureData {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> pixels; // RGBA8, top row first.
};

struct ModelData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<SubmeshData> submeshes;
    std::vector<MaterialData> materials;
    std::vector<TextureData> textures;
    uint32_t meshCount = 0;
};

// Builds the built-in demo model (a metallic torus knot). Never fails.
ModelData buildDemoModel();

// Loads FBX / OBJ / STL / GLB / GLTF / PLY / DAE / 3DS / OFF / X files via Assimp.
// Returns an empty string on success, or a short human-readable error message.
std::string loadModelFile(const std::string& path, ModelData& out);

} // namespace ld
