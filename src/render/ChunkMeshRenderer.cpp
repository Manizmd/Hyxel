#include "hyxel/render/ChunkMeshRenderer.hpp"

#include <SDL2/SDL_opengl.h>

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace hyxel {

namespace {

void appendQuad(std::vector<ChunkMeshRenderer::Vertex>& vertices, std::vector<uint32_t>& indices,
                const ChunkMeshRenderer::Vertex& a, const ChunkMeshRenderer::Vertex& b,
                const ChunkMeshRenderer::Vertex& c, const ChunkMeshRenderer::Vertex& d) {
    const uint32_t base = static_cast<uint32_t>(vertices.size());
    vertices.push_back(a);
    vertices.push_back(b);
    vertices.push_back(c);
    vertices.push_back(d);

    indices.push_back(base + 0);
    indices.push_back(base + 1);
    indices.push_back(base + 2);
    indices.push_back(base + 0);
    indices.push_back(base + 2);
    indices.push_back(base + 3);
}

float grassJitter(int x, int z) {
    const float n = std::sin(static_cast<float>(x) * 12.9898f + static_cast<float>(z) * 78.233f) * 43758.5453f;
    return (n - std::floor(n)) * 2.0f - 1.0f;
}

} // namespace

ChunkMeshRenderer::ChunkMeshRenderer(float voxelSize) : voxelSize_(voxelSize) {}

int64_t ChunkMeshRenderer::keyFor(int cx, int cz) const {
    return (static_cast<int64_t>(cx) << 32) ^ static_cast<uint32_t>(cz);
}

void ChunkMeshRenderer::setPerspective(float fovYRadians, float aspect, float nearPlane, float farPlane) const {
    const float f = 1.0f / std::tan(fovYRadians * 0.5f);
    const float m00 = f / aspect;
    const float m11 = f;
    const float m22 = (farPlane + nearPlane) / (nearPlane - farPlane);
    const float m23 = (2.0f * farPlane * nearPlane) / (nearPlane - farPlane);

    GLfloat m[16] = {
        m00, 0.0f, 0.0f, 0.0f,
        0.0f, m11, 0.0f, 0.0f,
        0.0f, 0.0f, m22, -1.0f,
        0.0f, 0.0f, m23, 0.0f,
    };

    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(m);
}

void ChunkMeshRenderer::buildMesh(const VoxelWorld& world, int cx, int cz, Mesh& outMesh) const {
    outMesh.vertices.clear();
    outMesh.indices.clear();

    const int chunkSize = world.chunkSize();

    for (int lz = 0; lz < chunkSize; ++lz) {
        for (int lx = 0; lx < chunkSize; ++lx) {
            const int wx = cx * chunkSize + lx;
            const int wz = cz * chunkSize + lz;

            for (int y = 0; y < world.height(); ++y) {
                if (!world.isSolid(wx, y, wz)) {
                    continue;
                }

                const float x0 = static_cast<float>(wx) * voxelSize_;
                const float x1 = static_cast<float>(wx + 1) * voxelSize_;
                const float y0 = static_cast<float>(y) * voxelSize_;
                const float y1 = static_cast<float>(y + 1) * voxelSize_;
                const float z0 = static_cast<float>(wz) * voxelSize_;
                const float z1 = static_cast<float>(wz + 1) * voxelSize_;

                const float jitter = grassJitter(wx, wz);
                const float topR = std::clamp(0.42f + jitter * 0.07f, 0.25f, 0.60f);
                const float topG = std::clamp(0.68f + jitter * 0.10f, 0.45f, 0.90f);
                const float topB = std::clamp(0.38f + jitter * 0.05f, 0.20f, 0.55f);
                const float sideR = 0.34f, sideG = 0.54f, sideB = 0.31f;
                const float darkR = 0.26f, darkG = 0.40f, darkB = 0.24f;

                if (!world.isSolid(wx + 1, y, wz)) {
                    appendQuad(outMesh.vertices, outMesh.indices,
                               {x1, y0, z0, sideR, sideG, sideB},
                               {x1, y1, z0, sideR, sideG, sideB},
                               {x1, y1, z1, sideR, sideG, sideB},
                               {x1, y0, z1, sideR, sideG, sideB});
                }
                if (!world.isSolid(wx - 1, y, wz)) {
                    appendQuad(outMesh.vertices, outMesh.indices,
                               {x0, y0, z1, sideR, sideG, sideB},
                               {x0, y1, z1, sideR, sideG, sideB},
                               {x0, y1, z0, sideR, sideG, sideB},
                               {x0, y0, z0, sideR, sideG, sideB});
                }
                if (!world.isSolid(wx, y + 1, wz)) {
                    appendQuad(outMesh.vertices, outMesh.indices,
                               {x0, y1, z0, topR, topG, topB},
                               {x0, y1, z1, topR, topG, topB},
                               {x1, y1, z1, topR, topG, topB},
                               {x1, y1, z0, topR, topG, topB});
                }
                if (!world.isSolid(wx, y - 1, wz)) {
                    appendQuad(outMesh.vertices, outMesh.indices,
                               {x0, y0, z1, darkR, darkG, darkB},
                               {x0, y0, z0, darkR, darkG, darkB},
                               {x1, y0, z0, darkR, darkG, darkB},
                               {x1, y0, z1, darkR, darkG, darkB});
                }
                if (!world.isSolid(wx, y, wz + 1)) {
                    appendQuad(outMesh.vertices, outMesh.indices,
                               {x1, y0, z1, sideR, sideG, sideB},
                               {x1, y1, z1, sideR, sideG, sideB},
                               {x0, y1, z1, sideR, sideG, sideB},
                               {x0, y0, z1, sideR, sideG, sideB});
                }
                if (!world.isSolid(wx, y, wz - 1)) {
                    appendQuad(outMesh.vertices, outMesh.indices,
                               {x0, y0, z0, sideR, sideG, sideB},
                               {x0, y1, z0, sideR, sideG, sideB},
                               {x1, y1, z0, sideR, sideG, sideB},
                               {x1, y0, z0, sideR, sideG, sideB});
                }
            }
        }
    }
}

void ChunkMeshRenderer::syncMeshes(const VoxelWorld& world) {
    const auto coords = world.loadedChunkCoords();
    std::unordered_set<int64_t> keep;
    keep.reserve(coords.size());

    for (const auto& c : coords) {
        const int cx = c.first;
        const int cz = c.second;
        const int64_t key = keyFor(cx, cz);
        keep.insert(key);
        if (meshes_.find(key) == meshes_.end()) {
            Mesh mesh;
            mesh.cx = cx;
            mesh.cz = cz;
            buildMesh(world, cx, cz, mesh);
            meshes_.emplace(key, std::move(mesh));
        }
    }

    for (auto it = meshes_.begin(); it != meshes_.end();) {
        if (keep.find(it->first) == keep.end()) {
            it = meshes_.erase(it);
        } else {
            ++it;
        }
    }
}

void ChunkMeshRenderer::syncAndRender(const VoxelWorld& world, const Player& camera, int screenWidth, int screenHeight) {
    syncMeshes(world);

    glViewport(0, 0, screenWidth, screenHeight);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    glClearColor(0.10f, 0.16f, 0.28f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    setPerspective(1.0f, static_cast<float>(screenWidth) / static_cast<float>(screenHeight), 0.05f, 220.0f);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glRotatef(-camera.pitch * 57.2958f, 1.0f, 0.0f, 0.0f);
    glRotatef(-camera.yaw * 57.2958f, 0.0f, 1.0f, 0.0f);
    glTranslatef(-camera.position.x, -camera.position.y, -camera.position.z);

    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);

    const float chunkWorldSize = static_cast<float>(world.chunkSize()) * voxelSize_;
    const float cullDistance = 70.0f;

    for (const auto& it : meshes_) {
        const Mesh& mesh = it.second;
        if (mesh.indices.empty()) {
            continue;
        }

        const float centerX = (static_cast<float>(mesh.cx) + 0.5f) * chunkWorldSize;
        const float centerZ = (static_cast<float>(mesh.cz) + 0.5f) * chunkWorldSize;
        const float dx = centerX - camera.position.x;
        const float dz = centerZ - camera.position.z;
        if ((dx * dx + dz * dz) > (cullDistance * cullDistance)) {
            continue;
        }

        glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &mesh.vertices[0].x);
        glColorPointer(3, GL_FLOAT, sizeof(Vertex), &mesh.vertices[0].r);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(mesh.indices.size()), GL_UNSIGNED_INT, mesh.indices.data());
    }

    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

} // namespace hyxel
