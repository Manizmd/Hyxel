#define GL_GLEXT_PROTOTYPES
#include "hyxel/render/ChunkMeshRenderer.hpp"

#include <SDL2/SDL_opengl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <unordered_set>

namespace hyxel {

namespace {

constexpr uint8_t kVoxelAir = 0;
constexpr uint8_t kVoxelGround = 1;
constexpr uint8_t kVoxelWater = 2;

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

void deleteBuffer(uint32_t& id) {
    if (id != 0) {
        const GLuint glId = static_cast<GLuint>(id);
        glDeleteBuffers(1, &glId);
        id = 0;
    }
}

void releaseMeshGpu(ChunkMeshRenderer::Mesh& mesh) {
    deleteBuffer(mesh.vbo);
    deleteBuffer(mesh.ibo);
    deleteBuffer(mesh.lodVbo);
    deleteBuffer(mesh.lodIbo);
    deleteBuffer(mesh.horizonVbo);
    deleteBuffer(mesh.horizonIbo);
    mesh.gpuUploaded = false;
    mesh.lodGpuUploaded = false;
    mesh.horizonGpuUploaded = false;
}

void uploadTier(const std::vector<ChunkMeshRenderer::Vertex>& vertices, const std::vector<uint32_t>& indices, uint32_t& vbo,
                uint32_t& ibo, bool& uploadedFlag) {
    if (uploadedFlag) {
        return;
    }
    if (vertices.empty() || indices.empty()) {
        uploadedFlag = true;
        return;
    }

    if (vbo == 0) {
        GLuint id = 0;
        glGenBuffers(1, &id);
        vbo = static_cast<uint32_t>(id);
    }
    if (ibo == 0) {
        GLuint id = 0;
        glGenBuffers(1, &id);
        ibo = static_cast<uint32_t>(id);
    }

    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(vbo));
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(ChunkMeshRenderer::Vertex)),
                 vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(ibo));
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(uint32_t)), indices.data(),
                 GL_STATIC_DRAW);
    uploadedFlag = true;
}

} // namespace

ChunkMeshRenderer::ChunkMeshRenderer(float voxelSize) : voxelSize_(voxelSize) {}

void ChunkMeshRenderer::setRenderDistance(float distance) {
    renderDistance_ = std::max(10.0f, distance);
}

void ChunkMeshRenderer::setMeshBudgets(int buildPerFrame, int rebuildPerFrame, int timeBudgetMs) {
    meshBuildBudgetPerFrame_ = std::clamp(buildPerFrame, 1, 64);
    meshRebuildBudgetPerFrame_ = std::clamp(rebuildPerFrame, 1, 64);
    meshTimeBudgetMs_ = std::clamp(timeBudgetMs, 1, 12);
}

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
    outMesh.lodVertices.clear();
    outMesh.lodIndices.clear();
    outMesh.horizonVertices.clear();
    outMesh.horizonIndices.clear();
    outMesh.gpuUploaded = false;
    outMesh.lodGpuUploaded = false;
    outMesh.horizonGpuUploaded = false;

    const int chunkSize = world.chunkSize();

    for (int lz = 0; lz < chunkSize; ++lz) {
        for (int lx = 0; lx < chunkSize; ++lx) {
            const int wx = cx * chunkSize + lx;
            const int wz = cz * chunkSize + lz;
            const int topY = world.columnTop(wx, wz);
            if (topY < 0) {
                continue;
            }

            const uint8_t topVoxel = world.voxelAt(wx, topY, wz);
            const float x0 = static_cast<float>(wx) * voxelSize_;
            const float x1 = static_cast<float>(wx + 1) * voxelSize_;
            const float z0 = static_cast<float>(wz) * voxelSize_;
            const float z1 = static_cast<float>(wz + 1) * voxelSize_;
            const float yTop = static_cast<float>(topY + 1) * voxelSize_;

            float topR = 0.0f;
            float topG = 0.0f;
            float topB = 0.0f;
            float sideR = 0.0f;
            float sideG = 0.0f;
            float sideB = 0.0f;
            if (topVoxel == kVoxelWater) {
                topR = 0.19f; topG = 0.45f; topB = 0.78f;
                sideR = 0.15f; sideG = 0.37f; sideB = 0.67f;
            } else {
                const float jitter = grassJitter(wx, wz);
                const float sideJitter = grassJitter(wx + topY * 3, wz - topY * 5);
                topR = std::clamp(0.42f + jitter * 0.07f, 0.25f, 0.60f);
                topG = std::clamp(0.68f + jitter * 0.10f, 0.45f, 0.90f);
                topB = std::clamp(0.38f + jitter * 0.05f, 0.20f, 0.55f);
                sideR = std::clamp(0.34f + sideJitter * 0.05f, 0.22f, 0.52f);
                sideG = std::clamp(0.54f + sideJitter * 0.08f, 0.34f, 0.76f);
                sideB = std::clamp(0.31f + sideJitter * 0.04f, 0.18f, 0.46f);
            }

            appendQuad(outMesh.vertices, outMesh.indices,
                       {x0, yTop, z0, topR, topG, topB},
                       {x0, yTop, z1, topR, topG, topB},
                       {x1, yTop, z1, topR, topG, topB},
                       {x1, yTop, z0, topR, topG, topB});

            auto appendColumnSide = [&](int nx, int nz, const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d) {
                if (!world.hasChunkDataAt(nx, nz)) {
                    return;
                }
                const int nTop = world.columnTop(nx, nz);
                if (nTop >= topY) {
                    return;
                }
                const float yBottom = static_cast<float>(std::max(0, nTop + 1)) * voxelSize_;
                appendQuad(outMesh.vertices, outMesh.indices,
                           {a.x, yBottom, a.z, sideR, sideG, sideB},
                           {b.x, yTop,    b.z, sideR, sideG, sideB},
                           {c.x, yTop,    c.z, sideR, sideG, sideB},
                           {d.x, yBottom, d.z, sideR, sideG, sideB});
            };

            appendColumnSide(wx + 1, wz, {x1, 0.0f, z0, 0, 0, 0}, {x1, yTop, z0, 0, 0, 0}, {x1, yTop, z1, 0, 0, 0}, {x1, 0.0f, z1, 0, 0, 0});
            appendColumnSide(wx - 1, wz, {x0, 0.0f, z1, 0, 0, 0}, {x0, yTop, z1, 0, 0, 0}, {x0, yTop, z0, 0, 0, 0}, {x0, 0.0f, z0, 0, 0, 0});
            appendColumnSide(wx, wz + 1, {x1, 0.0f, z1, 0, 0, 0}, {x1, yTop, z1, 0, 0, 0}, {x0, yTop, z1, 0, 0, 0}, {x0, 0.0f, z1, 0, 0, 0});
            appendColumnSide(wx, wz - 1, {x0, 0.0f, z0, 0, 0, 0}, {x0, yTop, z0, 0, 0, 0}, {x1, yTop, z0, 0, 0, 0}, {x1, 0.0f, z0, 0, 0, 0});
        }
    }

    // Fast heightfield LOD: avoids expensive full 3D voxel re-meshing for distant chunks.
    const int lodStep = lowSpecMode_ ? 8 : 4;
    auto sampleTopInCell = [&](int baseWx, int baseWz, int step, uint8_t& outTopVoxel) -> int {
        int bestY = -1;
        uint8_t bestVoxel = kVoxelAir;
        for (int dz = 0; dz < step; ++dz) {
            for (int dx = 0; dx < step; ++dx) {
                const int wx = baseWx + dx;
                const int wz = baseWz + dz;
                const int y = world.columnTop(wx, wz);
                if (y > bestY) {
                    bestY = y;
                    bestVoxel = world.voxelAt(wx, y, wz);
                }
            }
        }
        outTopVoxel = bestVoxel;
        return bestY;
    };

    for (int lz = 0; lz < chunkSize; lz += lodStep) {
        for (int lx = 0; lx < chunkSize; lx += lodStep) {
            const int wx0 = cx * chunkSize + lx;
            const int wz0 = cz * chunkSize + lz;
            uint8_t topVoxel = kVoxelAir;
            const int topY = sampleTopInCell(wx0, wz0, lodStep, topVoxel);
            if (topY < 0) {
                continue;
            }

            const float x0 = static_cast<float>(wx0) * voxelSize_;
            const float x1 = static_cast<float>(wx0 + lodStep) * voxelSize_;
            const float z0 = static_cast<float>(wz0) * voxelSize_;
            const float z1 = static_cast<float>(wz0 + lodStep) * voxelSize_;
            const float yTop = static_cast<float>(topY + 1) * voxelSize_;

            float topR = 0.0f;
            float topG = 0.0f;
            float topB = 0.0f;
            float sideR = 0.0f;
            float sideG = 0.0f;
            float sideB = 0.0f;
            if (topVoxel == kVoxelWater) {
                topR = 0.18f; topG = 0.40f; topB = 0.72f;
                sideR = 0.14f; sideG = 0.33f; sideB = 0.60f;
            } else {
                const float jitter = grassJitter(wx0, wz0);
                const float sideJitter = grassJitter(wx0 + topY * 2, wz0 - topY * 3);
                topR = std::clamp(0.40f + jitter * 0.06f, 0.25f, 0.60f);
                topG = std::clamp(0.64f + jitter * 0.08f, 0.45f, 0.90f);
                topB = std::clamp(0.36f + jitter * 0.05f, 0.20f, 0.55f);
                sideR = std::clamp(0.31f + sideJitter * 0.05f, 0.18f, 0.48f);
                sideG = std::clamp(0.49f + sideJitter * 0.08f, 0.30f, 0.72f);
                sideB = std::clamp(0.29f + sideJitter * 0.04f, 0.16f, 0.44f);
            }

            appendQuad(outMesh.lodVertices, outMesh.lodIndices,
                       {x0, yTop, z0, topR, topG, topB},
                       {x0, yTop, z1, topR, topG, topB},
                       {x1, yTop, z1, topR, topG, topB},
                       {x1, yTop, z0, topR, topG, topB});

            auto appendSideIfDrop = [&](int nWx, int nWz, float sx0, float sx1, float sz0, float sz1) {
                uint8_t neighborVoxel = kVoxelAir;
                const int nTop = sampleTopInCell(nWx, nWz, lodStep, neighborVoxel);
                if (nTop >= topY) {
                    return;
                }
                const float yBottom = static_cast<float>(std::max(0, nTop + 1)) * voxelSize_;
                appendQuad(outMesh.lodVertices, outMesh.lodIndices,
                           {sx0, yBottom, sz0, sideR, sideG, sideB},
                           {sx0, yTop,    sz0, sideR, sideG, sideB},
                           {sx1, yTop,    sz1, sideR, sideG, sideB},
                           {sx1, yBottom, sz1, sideR, sideG, sideB});
            };

            appendSideIfDrop(wx0 + lodStep, wz0, x1, x1, z0, z1);
            appendSideIfDrop(wx0 - lodStep, wz0, x0, x0, z1, z0);
            appendSideIfDrop(wx0, wz0 + lodStep, x1, x0, z1, z1);
            appendSideIfDrop(wx0, wz0 - lodStep, x0, x1, z0, z0);
        }
    }

    const int horizonStep = lowSpecMode_ ? 12 : 8;
    for (int lz = 0; lz < chunkSize; lz += horizonStep) {
        for (int lx = 0; lx < chunkSize; lx += horizonStep) {
            const int cellW = std::min(horizonStep, chunkSize - lx);
            const int cellD = std::min(horizonStep, chunkSize - lz);

            int bestY = -1;
            uint8_t topVoxel = kVoxelAir;
            for (int dz = 0; dz < cellD; ++dz) {
                for (int dx = 0; dx < cellW; ++dx) {
                    const int wx = cx * chunkSize + lx + dx;
                    const int wz = cz * chunkSize + lz + dz;
                    const int y = world.columnTop(wx, wz);
                    if (y >= 0 && y > bestY) {
                        bestY = y;
                        const uint8_t v = world.voxelAt(wx, y, wz);
                        topVoxel = (v == kVoxelAir) ? kVoxelGround : v;
                    }
                }
            }
            if (bestY < 0) {
                continue;
            }

            const int wx0 = cx * chunkSize + lx;
            const int wz0 = cz * chunkSize + lz;
            const float x0 = static_cast<float>(wx0) * voxelSize_;
            const float x1 = static_cast<float>(wx0 + cellW) * voxelSize_;
            const float z0 = static_cast<float>(wz0) * voxelSize_;
            const float z1 = static_cast<float>(wz0 + cellD) * voxelSize_;
            const float y1 = static_cast<float>(bestY + 1) * voxelSize_;

            float topR = 0.0f;
            float topG = 0.0f;
            float topB = 0.0f;
            if (topVoxel == kVoxelWater) {
                topR = 0.18f; topG = 0.39f; topB = 0.70f;
            } else {
                const float jitter = grassJitter(wx0, wz0);
                topR = std::clamp(0.40f + jitter * 0.05f, 0.24f, 0.58f);
                topG = std::clamp(0.63f + jitter * 0.07f, 0.42f, 0.86f);
                topB = std::clamp(0.35f + jitter * 0.04f, 0.19f, 0.52f);
            }

            appendQuad(outMesh.horizonVertices, outMesh.horizonIndices,
                       {x0, y1, z0, topR, topG, topB},
                       {x0, y1, z1, topR, topG, topB},
                       {x1, y1, z1, topR, topG, topB},
                       {x1, y1, z0, topR, topG, topB});
        }
    }
}

void ChunkMeshRenderer::syncMeshes(const VoxelWorld& world, const Player& camera) {
    const auto budgetStart = std::chrono::steady_clock::now();
    const auto meshTimeBudget = std::chrono::milliseconds(meshTimeBudgetMs_);
    const auto coords = world.loadedChunkCoords();
    std::unordered_set<int64_t> keep;
    keep.reserve(coords.size());

    struct MissingChunk {
        int cx = 0;
        int cz = 0;
        float distSq = 0.0f;
    };
    std::vector<MissingChunk> missing;
    missing.reserve(coords.size());

    const float chunkWorldSize = static_cast<float>(world.chunkSize()) * voxelSize_;

    for (const auto& c : coords) {
        const int cx = c.first;
        const int cz = c.second;
        const int64_t key = keyFor(cx, cz);
        keep.insert(key);
        if (meshes_.find(key) == meshes_.end()) {
            const float centerX = (static_cast<float>(cx) + 0.5f) * chunkWorldSize;
            const float centerZ = (static_cast<float>(cz) + 0.5f) * chunkWorldSize;
            const float dx = centerX - camera.position.x;
            const float dz = centerZ - camera.position.z;
            missing.push_back(MissingChunk{cx, cz, dx * dx + dz * dz});
        }
    }

    std::sort(missing.begin(), missing.end(),
              [](const MissingChunk& a, const MissingChunk& b) { return a.distSq < b.distSq; });

    auto markNeighborDirty = [&](int cx, int cz) {
        dirtyMeshes_.insert(keyFor(cx + 1, cz));
        dirtyMeshes_.insert(keyFor(cx - 1, cz));
        dirtyMeshes_.insert(keyFor(cx, cz + 1));
        dirtyMeshes_.insert(keyFor(cx, cz - 1));
    };

    const int buildCount = std::min(static_cast<int>(missing.size()), meshBuildBudgetPerFrame_);
    for (int i = 0; i < buildCount; ++i) {
        const MissingChunk& m = missing[static_cast<size_t>(i)];
        const int64_t key = keyFor(m.cx, m.cz);
        Mesh mesh;
        mesh.cx = m.cx;
        mesh.cz = m.cz;
        buildMesh(world, m.cx, m.cz, mesh);
        meshes_.emplace(key, std::move(mesh));
        markNeighborDirty(m.cx, m.cz);
        if (std::chrono::steady_clock::now() - budgetStart > meshTimeBudget) {
            break;
        }
    }

    for (auto it = meshes_.begin(); it != meshes_.end();) {
        if (keep.find(it->first) == keep.end()) {
            markNeighborDirty(it->second.cx, it->second.cz);
            dirtyMeshes_.erase(it->first);
            releaseMeshGpu(it->second);
            it = meshes_.erase(it);
        } else {
            ++it;
        }
    }

    int rebuilt = 0;
    for (auto it = dirtyMeshes_.begin(); it != dirtyMeshes_.end() && rebuilt < meshRebuildBudgetPerFrame_;) {
        const int64_t key = *it;
        auto meshIt = meshes_.find(key);
        if (meshIt == meshes_.end() || keep.find(key) == keep.end()) {
            it = dirtyMeshes_.erase(it);
            continue;
        }

        Mesh mesh;
        mesh.cx = meshIt->second.cx;
        mesh.cz = meshIt->second.cz;
        buildMesh(world, mesh.cx, mesh.cz, mesh);
        releaseMeshGpu(meshIt->second);
        meshIt->second = std::move(mesh);
        it = dirtyMeshes_.erase(it);
        ++rebuilt;
        if (std::chrono::steady_clock::now() - budgetStart > meshTimeBudget) {
            break;
        }
    }
}

void ChunkMeshRenderer::syncAndRender(const VoxelWorld& world, const Player& camera, int screenWidth, int screenHeight) {
    syncMeshes(world, camera);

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
    const float cullDistance = renderDistance_;

    const float lodStartDistance = renderDistance_ * (lowSpecMode_ ? 0.08f : 0.16f);
    const float lodStartSq = lodStartDistance * lodStartDistance;
    const float horizonStartDistance = renderDistance_ * (lowSpecMode_ ? 0.18f : 0.34f);
    const float horizonStartSq = horizonStartDistance * horizonStartDistance;
    const float cpuModeCullDistance = renderDistance_ * 0.40f;
    const float cpuModeCullSq = cpuModeCullDistance * cpuModeCullDistance;

    const float camForwardX = -std::sin(camera.yaw);
    const float camForwardZ = -std::cos(camera.yaw);
    // Conservative horizontal culling: only drop chunks significantly behind camera.
    const float minViewDot = lowSpecMode_ ? -0.20f : -0.35f;

    for (auto& it : meshes_) {
        Mesh& mesh = it.second;

        const float centerX = (static_cast<float>(mesh.cx) + 0.5f) * chunkWorldSize;
        const float centerZ = (static_cast<float>(mesh.cz) + 0.5f) * chunkWorldSize;
        const float dx = centerX - camera.position.x;
        const float dz = centerZ - camera.position.z;
        const float distSq = dx * dx + dz * dz;
        if (distSq > (cullDistance * cullDistance)) {
            continue;
        }

        if (distSq > 0.000001f) {
            const float invLen = 1.0f / std::sqrt(distSq);
            const float dirX = dx * invLen;
            const float dirZ = dz * invLen;
            const float viewDot = dirX * camForwardX + dirZ * camForwardZ;
            if (viewDot < minViewDot) {
                continue;
            }
        }

        const bool forceLodOnly = !gpuChunkRendering_;
        if (forceLodOnly && distSq > cpuModeCullSq) {
            continue;
        }

        const bool useHorizon = (distSq > horizonStartSq && !mesh.horizonIndices.empty());
        const bool useLod = forceLodOnly || (distSq > lodStartSq && !mesh.lodIndices.empty());

        if (useHorizon) {
            uploadTier(mesh.horizonVertices, mesh.horizonIndices, mesh.horizonVbo, mesh.horizonIbo, mesh.horizonGpuUploaded);
            if (mesh.horizonVbo == 0 || mesh.horizonIbo == 0) {
                continue;
            }
            glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(mesh.horizonVbo));
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(mesh.horizonIbo));
            glVertexPointer(3, GL_FLOAT, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, x)));
            glColorPointer(3, GL_FLOAT, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, r)));
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(mesh.horizonIndices.size()), GL_UNSIGNED_INT,
                           reinterpret_cast<const void*>(0));
        } else if (useLod) {
            uploadTier(mesh.lodVertices, mesh.lodIndices, mesh.lodVbo, mesh.lodIbo, mesh.lodGpuUploaded);
            if (mesh.lodVbo == 0 || mesh.lodIbo == 0) {
                continue;
            }
            glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(mesh.lodVbo));
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(mesh.lodIbo));
            glVertexPointer(3, GL_FLOAT, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, x)));
            glColorPointer(3, GL_FLOAT, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, r)));
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(mesh.lodIndices.size()), GL_UNSIGNED_INT,
                           reinterpret_cast<const void*>(0));
        } else {
            uploadTier(mesh.vertices, mesh.indices, mesh.vbo, mesh.ibo, mesh.gpuUploaded);
            if (mesh.vbo == 0 || mesh.ibo == 0) {
                continue;
            }
            glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(mesh.vbo));
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLuint>(mesh.ibo));
            glVertexPointer(3, GL_FLOAT, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, x)));
            glColorPointer(3, GL_FLOAT, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, r)));
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(mesh.indices.size()), GL_UNSIGNED_INT,
                           reinterpret_cast<const void*>(0));
        }
    }

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

} // namespace hyxel
