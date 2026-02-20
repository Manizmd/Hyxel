#pragma once

#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

#include "hyxel/math/Vec3.hpp"

namespace hyxel {

class VoxelWorld {
  public:
    VoxelWorld(int width, int height, int depth);

    void generateTerrain();
    void updateStreaming(const Vec3& playerPosition, float voxelSize, float cameraYaw);
    void setLoadRadiusChunks(int radius);
    void setStreamingTuning(int buildBudgetPerUpdate, int unloadBudgetPerUpdate, int streamTimeBudgetMs);
    int loadRadiusChunks() const { return loadRadiusChunks_; }
    bool hasChunkDataAt(int x, int z) const;
    int columnTop(int x, int z) const;
    int solidColumnTop(int x, int z) const;
    uint8_t voxelAt(int x, int y, int z) const;
    bool isSolid(int x, int y, int z) const;
    int width() const { return width_; }
    int height() const { return height_; }
    int depth() const { return depth_; }
    int chunkSize() const { return chunkSize_; }
    std::vector<std::pair<int, int>> loadedChunkCoords() const;

  private:
    struct Chunk {
        int cx = 0;
        int cz = 0;
        std::vector<uint8_t> blocks;
        std::vector<int16_t> topHeights;
    };

    int width_;
    int height_;
    int depth_;
    int chunkSize_ = 16;
    int loadRadiusChunks_ = 4;
    int chunkBuildBudgetPerUpdate_ = 3;
    int streamTimeBudgetMs_ = 2;
    int unloadMarginChunks_ = 2;
    int chunkUnloadBudgetPerUpdate_ = 10;
    mutable int lastStreamCenterCx_ = 0;
    mutable int lastStreamCenterCz_ = 0;
    mutable bool streamCenterInitialized_ = false;
    mutable bool streamFillComplete_ = false;
    mutable std::unordered_map<int64_t, Chunk> chunks_;

    int indexInChunk(int lx, int y, int lz) const;
    int floorDiv(int value, int divisor) const;
    int positiveMod(int value, int mod) const;
    int64_t chunkKey(int cx, int cz) const;

    Chunk& ensureChunk(int cx, int cz) const;
    void generateChunk(Chunk& chunk) const;
    int terrainHeightAt(int worldX, int worldZ) const;
};

} // namespace hyxel
