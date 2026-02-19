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

float ridgeNoise(float x, float z) {
    const float n = hashNoise(x, z);
    return 1.0f - std::abs(n);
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
    const float x = static_cast<float>(worldX);
    const float z = static_cast<float>(worldZ);

    // Broad biome control: negative => flatter plains, positive => mountain zones.
    const float biome = hashNoise(x * 0.20f, z * 0.20f);
    const float mountainMask = std::clamp((biome + 0.10f) * 0.85f, 0.0f, 1.0f);

    // Plains: low amplitude and smooth.
    const float plainBase = static_cast<float>(height_) * 0.20f;
    const float plainNoise = hashNoise(x * 0.45f, z * 0.45f) * 2.2f;
    const float plainWave = std::sin(x * 0.010f) * 1.3f + std::cos(z * 0.011f) * 1.1f;
    const float plains = plainBase + plainNoise + plainWave;

    // Mountains: stronger macro + ridge detail for big, noisy peaks.
    const float mountainBase = static_cast<float>(height_) * 0.28f;
    const float mountainShape = hashNoise(x * 0.08f, z * 0.08f) * 14.0f;
    const float ridge = ridgeNoise(x * 0.16f, z * 0.16f) * 22.0f;
    const float mountainDetail = hashNoise(x * 0.55f, z * 0.55f) * 3.5f;
    const float mountains = mountainBase + mountainShape + ridge + mountainDetail;

    const float blended = plains * (1.0f - mountainMask) + mountains * mountainMask;
    const int height = static_cast<int>(std::round(blended));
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

void VoxelWorld::setLoadRadiusChunks(int radius) {
    loadRadiusChunks_ = std::max(1, radius);
    streamCenterInitialized_ = false;
}

void VoxelWorld::updateStreaming(const Vec3& playerPosition, float voxelSize, float cameraYaw) {
    constexpr int kAlwaysKeepRadius = 1;
    constexpr float kDirectionalDotThreshold = -0.22f;

    const int cellX = static_cast<int>(std::floor(playerPosition.x / voxelSize));
    const int cellZ = static_cast<int>(std::floor(playerPosition.z / voxelSize));
    const int centerCx = floorDiv(cellX, chunkSize_);
    const int centerCz = floorDiv(cellZ, chunkSize_);
    lastStreamCenterCx_ = centerCx;
    lastStreamCenterCz_ = centerCz;
    streamCenterInitialized_ = true;

    std::unordered_set<int64_t> keep;
    const int residentRadius = std::max(1, loadRadiusChunks_);
    const float forwardX = -std::sin(cameraYaw);
    const float forwardZ = -std::cos(cameraYaw);

    for (int dz = -residentRadius; dz <= residentRadius; ++dz) {
        for (int dx = -residentRadius; dx <= residentRadius; ++dx) {
            const int chebyshevDist = std::max(std::abs(dx), std::abs(dz));
            if (chebyshevDist > residentRadius) {
                continue;
            }

            bool shouldKeep = (chebyshevDist <= kAlwaysKeepRadius);
            const int omnidirectionalRadius = std::max(kAlwaysKeepRadius, residentRadius / 2);
            if (!shouldKeep && chebyshevDist <= omnidirectionalRadius) {
                shouldKeep = true;
            }
            if (!shouldKeep) {
                const float distSq = static_cast<float>(dx * dx + dz * dz);
                if (distSq > 0.0001f) {
                    const float invLen = 1.0f / std::sqrt(distSq);
                    const float dirX = static_cast<float>(dx) * invLen;
                    const float dirZ = static_cast<float>(dz) * invLen;
                    const float dirDot = dirX * forwardX + dirZ * forwardZ;
                    shouldKeep = (dirDot >= kDirectionalDotThreshold);
                } else {
                    shouldKeep = true;
                }
            }

            if (!shouldKeep) {
                continue;
            }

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
