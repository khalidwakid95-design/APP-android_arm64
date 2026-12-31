#include "model_loader.h"
#include "math3d.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <assimp/material.h>

#include "stb_image.h"

#include <android/log.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#define LD_LOADER_TAG "LightDemenLoader"
#define LD_LOGW(...) __android_log_print(ANDROID_LOG_WARN, LD_LOADER_TAG, __VA_ARGS__)
#define LD_LOGI(...) __android_log_print(ANDROID_LOG_INFO, LD_LOADER_TAG, __VA_ARGS__)

namespace ld {
namespace {

constexpr size_t kMaxVertices = 3000000;
constexpr size_t kMaxTriangles = 2500000;
constexpr size_t kMaxTextureBytes = 128ull * 1024ull * 1024ull;
constexpr int kMaxTextureDim = 4096;
constexpr size_t kMaxTextures = 64;

void normalizeModel(ModelData& data) {
    if (data.vertices.empty()) return;
    Vec3 mn{1e30f, 1e30f, 1e30f};
    Vec3 mx{-1e30f, -1e30f, -1e30f};
    for (const Vertex& v : data.vertices) {
        mn.x = std::min(mn.x, v.pos[0]); mn.y = std::min(mn.y, v.pos[1]); mn.z = std::min(mn.z, v.pos[2]);
        mx.x = std::max(mx.x, v.pos[0]); mx.y = std::max(mx.y, v.pos[1]); mx.z = std::max(mx.z, v.pos[2]);
    }
    const float sx = mx.x - mn.x;
    const float sy = mx.y - mn.y;
    const float sz = mx.z - mn.z;
    const float maxDim = std::max(sx, std::max(sy, sz));
    if (!(maxDim > 1e-8f) || !std::isfinite(maxDim)) return;

    const float scale = 1.65f / maxDim;
    const float cx = (mn.x + mx.x) * 0.5f;
    const float cz = (mn.z + mx.z) * 0.5f;
    for (Vertex& v : data.vertices) {
        v.pos[0] = (v.pos[0] - cx) * scale;
        v.pos[1] = (v.pos[1] - mn.y) * scale;
        v.pos[2] = (v.pos[2] - cz) * scale;
    }
}

std::string directoryOf(const std::string& path) {
    const size_t pos = path.find_last_of("/\\");
    return (pos == std::string::npos) ? std::string(".") : path.substr(0, pos);
}

std::string baseNameOf(const std::string& path) {
    const size_t pos = path.find_last_of("/\\");
    return (pos == std::string::npos) ? path : path.substr(pos + 1);
}

void normalizeSlashes(std::string& s) {
    for (char& c : s) {
        if (c == '\\') c = '/';
    }
}

bool decodeTextureFile(const std::string& file, TextureData& out) {
    int w = 0, h = 0, comp = 0;
    stbi_uc* pixels = stbi_load(file.c_str(), &w, &h, &comp, 4);
    if (!pixels) return false;
    if (w <= 0 || h <= 0 || w > kMaxTextureDim || h > kMaxTextureDim) {
        stbi_image_free(pixels);
        return false;
    }
    out.width = w;
    out.height = h;
    out.pixels.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    stbi_image_free(pixels);
    return true;
}

bool decodeTextureEmbedded(const aiTexture* tex, TextureData& out) {
    if (!tex || !tex->pcData) return false;
    if (tex->mHeight == 0) {
        // Compressed file (PNG / JPG / etc.) stored in memory.
        if (tex->mWidth == 0 || tex->mWidth > 64u * 1024u * 1024u) return false;
        int w = 0, h = 0, comp = 0;
        stbi_uc* pixels = stbi_load_from_memory(
            reinterpret_cast<const stbi_uc*>(tex->pcData),
            static_cast<int>(tex->mWidth), &w, &h, &comp, 4);
        if (!pixels) return false;
        if (w <= 0 || h <= 0 || w > kMaxTextureDim || h > kMaxTextureDim) {
            stbi_image_free(pixels);
            return false;
        }
        out.width = w;
        out.height = h;
        out.pixels.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
        stbi_image_free(pixels);
        return true;
    }

    // Raw uncompressed BGRA texels.
    const int w = static_cast<int>(tex->mWidth);
    const int h = static_cast<int>(tex->mHeight);
    if (w <= 0 || h <= 0 || w > kMaxTextureDim || h > kMaxTextureDim) return false;
    out.width = w;
    out.height = h;
    out.pixels.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    for (size_t i = 0; i < static_cast<size_t>(w) * static_cast<size_t>(h); ++i) {
        const aiTexel& px = tex->pcData[i];
        out.pixels[i * 4 + 0] = px.r;
        out.pixels[i * 4 + 1] = px.g;
        out.pixels[i * 4 + 2] = px.b;
        out.pixels[i * 4 + 3] = px.a;
    }
    return true;
}

bool loadMaterialTexture(const aiMaterial* mat, const aiScene* scene, const std::string& baseDir,
                         TextureData& out, const std::string& debugName) {
    aiString texPath;
    aiReturn res = aiGetMaterialTexture(mat, aiTextureType_BASE_COLOR, 0, &texPath);
    if (res != AI_SUCCESS) {
        res = aiGetMaterialTexture(mat, aiTextureType_DIFFUSE, 0, &texPath);
    }
    if (res != AI_SUCCESS || texPath.length == 0) return false;

    const std::string rawPath(texPath.C_Str());
    const aiTexture* embedded = scene->GetEmbeddedTexture(rawPath.c_str());
    if (embedded) {
        if (decodeTextureEmbedded(embedded, out)) return true;
        LD_LOGW("Failed to decode embedded texture %s (%s)", rawPath.c_str(), debugName.c_str());
        return false;
    }

    std::string path = rawPath;
    normalizeSlashes(path);
    std::vector<std::string> candidates;
    if (!path.empty() && path[0] == '/') {
        candidates.push_back(path);
    } else {
        candidates.push_back(baseDir + "/" + path);
        const std::string base = baseNameOf(path);
        if (base != path) candidates.push_back(baseDir + "/" + base);
        candidates.push_back(base);
        candidates.push_back(path);
    }
    for (const std::string& candidate : candidates) {
        if (decodeTextureFile(candidate, out)) return true;
    }
    LD_LOGW("External texture not found/decodable: %s (%s)", rawPath.c_str(), debugName.c_str());
    return false;
}

MaterialData parseMaterial(const aiMaterial* mat, const aiScene* scene, const std::string& baseDir,
                           ModelData& out, size_t& textureBytes) {
    MaterialData md;

    aiColor4D c(1.0f, 1.0f, 1.0f, 1.0f);
    if (aiGetMaterialColor(mat, AI_MATKEY_BASE_COLOR, &c) != AI_SUCCESS) {
        if (aiGetMaterialColor(mat, AI_MATKEY_COLOR_DIFFUSE, &c) != AI_SUCCESS) {
            c = aiColor4D(1.0f, 1.0f, 1.0f, 1.0f);
        }
    }
    md.baseColor[0] = std::min(1.0f, std::max(0.0f, c.r));
    md.baseColor[1] = std::min(1.0f, std::max(0.0f, c.g));
    md.baseColor[2] = std::min(1.0f, std::max(0.0f, c.b));
    md.baseColor[3] = 1.0f;

    float v = 0.0f;
    if (aiGetMaterialFloat(mat, AI_MATKEY_METALLIC_FACTOR, &v) == AI_SUCCESS) {
        md.metallic = clampf(v, 0.0f, 1.0f);
    } else {
        md.metallic = 0.0f;
    }

    bool gotRoughness = false;
    if (aiGetMaterialFloat(mat, AI_MATKEY_ROUGHNESS_FACTOR, &v) == AI_SUCCESS) {
        md.roughness = clampf(v, 0.045f, 1.0f);
        gotRoughness = true;
    }
    if (!gotRoughness && aiGetMaterialFloat(mat, AI_MATKEY_GLOSSINESS_FACTOR, &v) == AI_SUCCESS) {
        md.roughness = clampf(1.0f - v, 0.045f, 1.0f);
        gotRoughness = true;
    }
    if (!gotRoughness && aiGetMaterialFloat(mat, AI_MATKEY_SHININESS, &v) == AI_SUCCESS) {
        md.roughness = clampf(std::sqrt(2.0f / (v + 2.0f)), 0.045f, 1.0f);
        gotRoughness = true;
    }
    if (!gotRoughness) md.roughness = 0.55f;

    aiColor4D em(0.0f, 0.0f, 0.0f, 1.0f);
    if (aiGetMaterialColor(mat, AI_MATKEY_COLOR_EMISSIVE, &em) == AI_SUCCESS) {
        md.emissive[0] = clampf(em.r, 0.0f, 4.0f);
        md.emissive[1] = clampf(em.g, 0.0f, 4.0f);
        md.emissive[2] = clampf(em.b, 0.0f, 4.0f);
    }

    if (out.textures.size() < kMaxTextures) {
        TextureData tex;
        if (loadMaterialTexture(mat, scene, baseDir, tex, mat->GetName().C_Str())) {
            const size_t bytes = tex.pixels.size();
            if (textureBytes + bytes <= kMaxTextureBytes) {
                textureBytes += bytes;
                out.textures.push_back(std::move(tex));
                md.textureIndex = static_cast<uint32_t>(out.textures.size()); // 1-based
            } else {
                LD_LOGW("Texture memory budget reached; using material color for %s", mat->GetName().C_Str());
            }
        }
    }
    return md;
}

void countGeometry(const aiNode* node, const aiScene* scene, size_t& vertices, size_t& triangles) {
    for (unsigned i = 0; i < node->mNumMeshes; ++i) {
        const aiMesh* mesh = scene->mMeshes[node->mMeshes[i]];
        vertices += mesh->mNumVertices;
        triangles += mesh->mNumFaces;
    }
    for (unsigned i = 0; i < node->mNumChildren; ++i) {
        countGeometry(node->mChildren[i], scene, vertices, triangles);
    }
}

void processNode(const aiNode* node, const aiScene* scene, const aiMatrix4x4& parent,
                 ModelData& out) {
    const aiMatrix4x4 transform = parent * node->mTransformation;

    aiMatrix3x3 normalMatrix(transform);
    normalMatrix.Inverse();
    normalMatrix.Transpose();

    for (unsigned mi = 0; mi < node->mNumMeshes; ++mi) {
        const aiMesh* mesh = scene->mMeshes[node->mMeshes[mi]];
        if (mesh->mNumVertices == 0 || mesh->mNumFaces == 0) continue;
        if (mesh->mPrimitiveTypes != 0 && !(mesh->mPrimitiveTypes & aiPrimitiveType_TRIANGLE)) continue;

        uint32_t materialIndex = 0;
        if (mesh->mMaterialIndex < out.materials.size()) materialIndex = mesh->mMaterialIndex;

        const uint32_t baseVertex = static_cast<uint32_t>(out.vertices.size());
        out.vertices.reserve(out.vertices.size() + mesh->mNumVertices);

        const bool hasNormals = mesh->HasNormals();
        const bool hasUv = mesh->HasTextureCoords(0);
        const bool hasColors = mesh->HasVertexColors(0);

        for (unsigned vi = 0; vi < mesh->mNumVertices; ++vi) {
            Vertex v{};
            const aiVector3D p = transform * mesh->mVertices[vi];
            v.pos[0] = std::isfinite(p.x) ? p.x : 0.0f;
            v.pos[1] = std::isfinite(p.y) ? p.y : 0.0f;
            v.pos[2] = std::isfinite(p.z) ? p.z : 0.0f;

            if (hasNormals) {
                aiVector3D n = normalMatrix * mesh->mNormals[vi];
                if (n.SquareLength() > 1e-12f && std::isfinite(n.x) && std::isfinite(n.y) && std::isfinite(n.z)) {
                    n.Normalize();
                    v.normal[0] = n.x; v.normal[1] = n.y; v.normal[2] = n.z;
                } else {
                    v.normal[0] = 0.0f; v.normal[1] = 1.0f; v.normal[2] = 0.0f;
                }
            } else {
                v.normal[0] = 0.0f; v.normal[1] = 1.0f; v.normal[2] = 0.0f;
            }

            if (hasUv) {
                const aiVector3D uv = mesh->mTextureCoords[0][vi];
                v.uv[0] = std::isfinite(uv.x) ? uv.x : 0.0f;
                v.uv[1] = std::isfinite(uv.y) ? uv.y : 0.0f;
            } else {
                v.uv[0] = 0.0f; v.uv[1] = 0.0f;
            }

            if (hasColors) {
                const aiColor4D col = mesh->mColors[0][vi];
                v.color[0] = clampf(col.r, 0.0f, 1.0f);
                v.color[1] = clampf(col.g, 0.0f, 1.0f);
                v.color[2] = clampf(col.b, 0.0f, 1.0f);
                v.color[3] = 1.0f;
            } else {
                v.color[0] = v.color[1] = v.color[2] = v.color[3] = 1.0f;
            }
            out.vertices.push_back(v);
        }

        const size_t firstIndex = out.indices.size();
        for (unsigned fi = 0; fi < mesh->mNumFaces; ++fi) {
            const aiFace& face = mesh->mFaces[fi];
            if (face.mNumIndices != 3) continue;
            const unsigned i0 = face.mIndices[0];
            const unsigned i1 = face.mIndices[1];
            const unsigned i2 = face.mIndices[2];
            if (i0 >= mesh->mNumVertices || i1 >= mesh->mNumVertices || i2 >= mesh->mNumVertices) continue;
            if (i0 == i1 || i1 == i2 || i0 == i2) continue;
            out.indices.push_back(baseVertex + i0);
            out.indices.push_back(baseVertex + i1);
            out.indices.push_back(baseVertex + i2);
        }
        const size_t added = out.indices.size() - firstIndex;
        if (added > 0) {
            SubmeshData sm;
            sm.firstIndex = static_cast<uint32_t>(firstIndex);
            sm.indexCount = static_cast<uint32_t>(added);
            sm.materialIndex = materialIndex;
            out.submeshes.push_back(sm);
            out.meshCount += 1;
        }
    }

    for (unsigned i = 0; i < node->mNumChildren; ++i) {
        processNode(node->mChildren[i], scene, transform, out);
    }
}

} // namespace

std::string loadModelFile(const std::string& path, ModelData& out) {
    out = ModelData{};

    Assimp::Importer importer;
    const unsigned flags = aiProcess_Triangulate |
                           aiProcess_GenSmoothNormals |
                           aiProcess_JoinIdenticalVertices |
                           aiProcess_ImproveCacheLocality;
    const aiScene* scene = importer.ReadFile(path, flags);
    if (!scene || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || !scene->mRootNode) {
        const char* err = importer.GetErrorString();
        std::string msg = (err && err[0]) ? std::string(err) : std::string("Unsupported or damaged model file");
        // Trim trailing newlines.
        while (!msg.empty() && (msg.back() == '\n' || msg.back() == '\r' || msg.back() == ' ')) msg.pop_back();
        if (msg.empty()) msg = "Unsupported or damaged model file";
        return msg;
    }

    if (scene->mNumMeshes == 0) {
        return "No geometry found in file";
    }

    size_t approxVertices = 0;
    size_t approxFaces = 0;
    countGeometry(scene->mRootNode, scene, approxVertices, approxFaces);
    if (approxVertices > kMaxVertices || approxFaces > kMaxTriangles) {
        return "Model is too large for this device (limit: 3M vertices / 2.5M triangles)";
    }

    out.vertices.reserve(approxVertices);
    out.indices.reserve(approxFaces * 3);

    const std::string baseDir = directoryOf(path);
    size_t textureBytes = 0;
    for (unsigned i = 0; i < scene->mNumMaterials; ++i) {
        out.materials.push_back(parseMaterial(scene->mMaterials[i], scene, baseDir, out, textureBytes));
    }
    if (out.materials.empty()) {
        out.materials.push_back(MaterialData{});
    }

    processNode(scene->mRootNode, scene, aiMatrix4x4(), out);

    if (out.vertices.empty() || out.indices.empty() || out.submeshes.empty()) {
        out = ModelData{};
        return "No triangle geometry found in file";
    }

    normalizeModel(out);
    LD_LOGI("Loaded %s: %zu vertices, %zu triangles, %zu meshes, %zu materials, %zu textures",
            baseNameOf(path).c_str(), out.vertices.size(), out.indices.size() / 3,
            out.submeshes.size(), out.materials.size(), out.textures.size());
    return {};
}

ModelData buildDemoModel() {
    ModelData out;

    const int segments = 220;
    const int sides = 22;
    const float radius = 0.14f;
    const float twoPi = 6.28318530718f;

    auto curve = [](float t) -> Vec3 {
        // Trefoil knot.
        const float r = 0.34f;
        return Vec3{
            (std::sin(t) + 2.0f * std::sin(2.0f * t)) * r,
            (std::cos(t) - 2.0f * std::cos(2.0f * t)) * r,
            (-std::sin(3.0f * t)) * r
        };
    };

    const Vec3 reference = normalize(Vec3{0.31f, 0.15f, 0.94f});
    out.vertices.reserve(static_cast<size_t>(segments) * sides);
    out.indices.reserve(static_cast<size_t>(segments) * sides * 6);

    for (int i = 0; i < segments; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(segments);
        const float t = u * twoPi;
        const float eps = 0.0015f;
        const Vec3 c = curve(t);
        const Vec3 tangent = normalize(curve(t + eps) - curve(t - eps));
        const Vec3 binormal = normalize(cross(tangent, reference));
        const Vec3 normalDir = normalize(cross(binormal, tangent));

        for (int j = 0; j < sides; ++j) {
            const float v = static_cast<float>(j) / static_cast<float>(sides);
            const float phi = v * twoPi;
            const float cp = std::cos(phi);
            const float sp = std::sin(phi);
            const Vec3 n = normalDir * cp + binormal * sp;
            const Vec3 p = c + n * radius;

            Vertex vert{};
            vert.pos[0] = p.x; vert.pos[1] = p.y; vert.pos[2] = p.z;
            vert.normal[0] = n.x; vert.normal[1] = n.y; vert.normal[2] = n.z;
            vert.uv[0] = u * 5.0f; vert.uv[1] = v;
            vert.color[0] = vert.color[1] = vert.color[2] = vert.color[3] = 1.0f;
            out.vertices.push_back(vert);
        }
    }

    for (int i = 0; i < segments; ++i) {
        const int ni = (i + 1) % segments;
        for (int j = 0; j < sides; ++j) {
            const int nj = (j + 1) % sides;
            const uint32_t a = static_cast<uint32_t>(i * sides + j);
            const uint32_t b = static_cast<uint32_t>(ni * sides + j);
            const uint32_t c = static_cast<uint32_t>(i * sides + nj);
            const uint32_t d = static_cast<uint32_t>(ni * sides + nj);
            out.indices.push_back(a); out.indices.push_back(b); out.indices.push_back(c);
            out.indices.push_back(c); out.indices.push_back(b); out.indices.push_back(d);
        }
    }

    SubmeshData sm;
    sm.firstIndex = 0;
    sm.indexCount = static_cast<uint32_t>(out.indices.size());
    sm.materialIndex = 0;
    out.submeshes.push_back(sm);
    out.meshCount = 1;

    MaterialData mat;
    mat.baseColor[0] = 1.0f;
    mat.baseColor[1] = 0.46f;
    mat.baseColor[2] = 0.10f;
    mat.baseColor[3] = 1.0f;
    mat.roughness = 0.22f;
    mat.metallic = 0.88f;
    mat.emissive[0] = 0.035f;
    mat.emissive[1] = 0.012f;
    mat.emissive[2] = 0.004f;
    out.materials.push_back(mat);

    normalizeModel(out);
    return out;
}

} // namespace ld
