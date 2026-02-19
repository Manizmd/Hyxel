#pragma once

#include <cstdint>
#include <unordered_map>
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
    };

    explicit ChunkMeshRenderer(float voxelSize);
    void setRenderDistance(float distance);
    void setGpuChunkRendering(bool enabled) { gpuChunkRendering_ = enabled; }
    bool gpuChunkRendering() const { return gpuChunkRendering_; }

    void syncAndRender(const VoxelWorld& world, const Player& camera, int screenWidth, int screenHeight);

  private:
    float voxelSize_;
    float renderDistance_ = 70.0f;
    bool gpuChunkRendering_ = true;
    int meshBuildBudgetPerFrame_ = 1;
    std::unordered_map<int64_t, Mesh> meshes_;

    int64_t keyFor(int cx, int cz) const;
    void syncMeshes(const VoxelWorld& world, const Player& camera);
    void buildMesh(const VoxelWorld& world, int cx, int cz, Mesh& outMesh) const;
    void setPerspective(float fovYRadians, float aspect, float nearPlane, float farPlane) const;
};

} // namespace hyxel
