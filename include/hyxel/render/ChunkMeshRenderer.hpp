#pragma once

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "hyxel/game/Player.hpp"
#include "hyxel/world/VoxelWorld.hpp"

namespace hyxel {

class ChunkMeshRenderer {
  public:
    struct Vertex {
        float x;
        float y;
        float z;
        float r;
        float g;
        float b;
    };

    struct Mesh {
        int cx = 0;
        int cz = 0;
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        std::vector<Vertex> lodVertices;
        std::vector<uint32_t> lodIndices;
        std::vector<Vertex> horizonVertices;
        std::vector<uint32_t> horizonIndices;
        uint32_t vbo = 0;
        uint32_t ibo = 0;
        uint32_t lodVbo = 0;
        uint32_t lodIbo = 0;
        uint32_t horizonVbo = 0;
        uint32_t horizonIbo = 0;
        bool gpuUploaded = false;
        bool lodGpuUploaded = false;
        bool horizonGpuUploaded = false;
    };

    explicit ChunkMeshRenderer(float voxelSize);
    void setRenderDistance(float distance);
    void setGpuChunkRendering(bool enabled) { gpuChunkRendering_ = enabled; }
    bool gpuChunkRendering() const { return gpuChunkRendering_; }
    void setLowSpecMode(bool enabled) { lowSpecMode_ = enabled; }
    bool lowSpecMode() const { return lowSpecMode_; }
    void setMeshBudgets(int buildPerFrame, int rebuildPerFrame, int timeBudgetMs);

    void syncAndRender(const VoxelWorld& world, const Player& camera, int screenWidth, int screenHeight);

  private:
    float voxelSize_;
    float renderDistance_ = 70.0f;
    bool gpuChunkRendering_ = true;
    bool lowSpecMode_ = false;
    int meshBuildBudgetPerFrame_ = 2;
    int meshRebuildBudgetPerFrame_ = 2;
    int meshTimeBudgetMs_ = 2;
    std::unordered_map<int64_t, Mesh> meshes_;
    std::unordered_set<int64_t> dirtyMeshes_;

    int64_t keyFor(int cx, int cz) const;
    void syncMeshes(const VoxelWorld& world, const Player& camera);
    void buildMesh(const VoxelWorld& world, int cx, int cz, Mesh& outMesh) const;
    void setPerspective(float fovYRadians, float aspect, float nearPlane, float farPlane) const;
};

} // namespace hyxel
