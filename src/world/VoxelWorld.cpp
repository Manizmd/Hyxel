#include "hyxel/world/VoxelWorld.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace hyxel {

namespace {

float hashNoise(float x, float z) {
    const float n = std::sin(x * 0.071f) * std::cos(z * 0.063f);
    const float n2 = std::sin((x + z) * 0.027f) * std::cos((x - z) * 0.031f);
    return n * 0.65f + n2 * 0.35f;
}

} // namespace

VoxelWorld::VoxelWorld(int width, int height, int depth) : width_(width), height_(height), depth_(depth) {}

int VoxelWorld::indexInChunk(int lx, int y, int lz) const {
    return lx + y * chunkSize_ + lz * chunkSize_ * height_;
}

int VoxelWorld::floorDiv(int value, int divisor) const {
    int q = value / divisor;
    int r = value % divisor;
    if (r != 0 && ((r > 0) != (divisor > 0))) {
        --q;
    }
    return q;
}

int VoxelWorld::positiveMod(int value, int mod) const {
    int r = value % mod;
    if (r < 0) {
        r += mod;
    }
    return r;
}

int64_t VoxelWorld::chunkKey(int cx, int cz) const {
    return (static_cast<int64_t>(cx) << 32) ^ static_cast<uint32_t>(cz);
}

int VoxelWorld::terrainHeightAt(int worldX, int worldZ) const {
    const float h = hashNoise(static_cast<float>(worldX), static_cast<float>(worldZ));
    const float wave = std::sin(static_cast<float>(worldX) * 0.021f) * 6.0f + std::cos(static_cast<float>(worldZ) * 0.017f) * 5.0f;
    const int height = static_cast<int>(std::round(static_cast<float>(height_) * 0.22f + h * 9.0f + wave));
    return std::clamp(height, 2, height_ - 2);
}

void VoxelWorld::generateChunk(Chunk& chunk) const {
    chunk.blocks.assign(static_cast<size_t>(chunkSize_ * height_ * chunkSize_), 0);

    for (int lz = 0; lz < chunkSize_; ++lz) {
        for (int lx = 0; lx < chunkSize_; ++lx) {
            const int worldX = chunk.cx * chunkSize_ + lx;
            const int worldZ = chunk.cz * chunkSize_ + lz;
            const int ground = terrainHeightAt(worldX, worldZ);

            for (int y = 0; y <= ground; ++y) {
                chunk.blocks[static_cast<size_t>(indexInChunk(lx, y, lz))] = 1;
            }

            if (((worldX * 31) ^ (worldZ * 17)) % 43 == 0 && ground + 3 < height_) {
                chunk.blocks[static_cast<size_t>(indexInChunk(lx, ground + 1, lz))] = 1;
                chunk.blocks[static_cast<size_t>(indexInChunk(lx, ground + 2, lz))] = 1;
                chunk.blocks[static_cast<size_t>(indexInChunk(lx, ground + 3, lz))] = 1;
            }
        }
    }
}

VoxelWorld::Chunk& VoxelWorld::ensureChunk(int cx, int cz) const {
    const int64_t key = chunkKey(cx, cz);
    auto it = chunks_.find(key);
    if (it != chunks_.end()) {
        return it->second;
    }

    Chunk chunk;
    chunk.cx = cx;
    chunk.cz = cz;
    generateChunk(chunk);

    auto [insertedIt, _] = chunks_.emplace(key, std::move(chunk));
    return insertedIt->second;
}

void VoxelWorld::generateTerrain() {
    chunks_.clear();
    streamCenterInitialized_ = false;
}

void VoxelWorld::updateStreaming(const Vec3& playerPosition, float voxelSize) {
    const int cellX = static_cast<int>(std::floor(playerPosition.x / voxelSize));
    const int cellZ = static_cast<int>(std::floor(playerPosition.z / voxelSize));
    const int centerCx = floorDiv(cellX, chunkSize_);
    const int centerCz = floorDiv(cellZ, chunkSize_);
    if (streamCenterInitialized_ && centerCx == lastStreamCenterCx_ && centerCz == lastStreamCenterCz_) {
        return;
    }
    lastStreamCenterCx_ = centerCx;
    lastStreamCenterCz_ = centerCz;
    streamCenterInitialized_ = true;

    std::unordered_set<int64_t> keep;
    const int radius = loadRadiusChunks_;
    for (int dz = -radius; dz <= radius; ++dz) {
        for (int dx = -radius; dx <= radius; ++dx) {
            const int cx = centerCx + dx;
            const int cz = centerCz + dz;
            const int64_t key = chunkKey(cx, cz);
            keep.insert(key);
            ensureChunk(cx, cz);
        }
    }

    for (auto it = chunks_.begin(); it != chunks_.end();) {
        if (keep.find(it->first) == keep.end()) {
            it = chunks_.erase(it);
        } else {
            ++it;
        }
    }
}

std::vector<std::pair<int, int>> VoxelWorld::loadedChunkCoords() const {
    std::vector<std::pair<int, int>> coords;
    coords.reserve(chunks_.size());
    for (const auto& it : chunks_) {
        coords.emplace_back(it.second.cx, it.second.cz);
    }
    return coords;
}

bool VoxelWorld::isSolid(int x, int y, int z) const {
    if (y < 0) {
        return true;
    }
    if (y >= height_) {
        return false;
    }

    const int cx = floorDiv(x, chunkSize_);
    const int cz = floorDiv(z, chunkSize_);
    const int lx = positiveMod(x, chunkSize_);
    const int lz = positiveMod(z, chunkSize_);

    const int64_t key = chunkKey(cx, cz);
    auto it = chunks_.find(key);
    if (it == chunks_.end()) {
        return false;
    }

    return it->second.blocks[static_cast<size_t>(indexInChunk(lx, y, lz))] != 0;
}

} // namespace hyxel
