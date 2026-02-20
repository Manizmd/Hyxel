#include "hyxel/world/VoxelWorld.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <unordered_set>

namespace hyxel {

namespace {

constexpr uint8_t kVoxelAir = 0;
constexpr uint8_t kVoxelGround = 1;
constexpr uint8_t kVoxelWater = 2;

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
    const float warpX = x + hashNoise(x * 0.07f + 19.0f, z * 0.07f - 41.0f) * 18.0f;
    const float warpZ = z + hashNoise(x * 0.07f - 73.0f, z * 0.07f + 27.0f) * 18.0f;

    // Broad biome control: negative => flatter plains, positive => mountain zones.
    const float biome = hashNoise(warpX * 0.10f, warpZ * 0.10f);
    const float mountainMask = std::clamp((biome + 0.12f) * 0.95f, 0.0f, 1.0f);

    // Plains: low amplitude and smooth.
    const float plainBase = static_cast<float>(height_) * 0.20f;
    const float plainNoise = hashNoise(warpX * 0.30f, warpZ * 0.30f) * 14.0f;
    const float plainWave = std::sin(warpX * 0.005f) * 8.5f + std::cos(warpZ * 0.0055f) * 7.5f;
    const float plains = plainBase + plainNoise + plainWave;

    // Mountains: huge macro relief with ridge sharpening.
    const float mountainBase = static_cast<float>(height_) * 0.38f;
    const float mountainShape = hashNoise(warpX * 0.030f, warpZ * 0.030f) * 190.0f;
    const float ridge = ridgeNoise(warpX * 0.055f, warpZ * 0.055f) * 280.0f;
    const float mountainDetail = hashNoise(warpX * 0.22f, warpZ * 0.22f) * 32.0f;
    const float mountains = mountainBase + mountainShape + ridge + mountainDetail;

    const float blended = plains * (1.0f - mountainMask) + mountains * mountainMask;
    // Add fine variation so large areas do not quantize into perfectly flat layers.
    const float micro = hashNoise(warpX * 1.40f + 37.0f, warpZ * 1.40f - 21.0f) * 5.0f +
                        std::sin(warpX * 0.23f + warpZ * 0.11f) * 2.2f;
    const int grainSeed = (worldX * 73428767) ^ (worldZ * 912931) ^ (worldX * worldZ * 17);
    const float grain = (static_cast<float>(grainSeed & 7) - 3.5f) * 0.45f;
    const int height = static_cast<int>(std::floor(blended + micro + grain));
    return std::clamp(height, 2, height_ - 2);
}

void VoxelWorld::generateChunk(Chunk& chunk) const {
    chunk.blocks.assign(static_cast<size_t>(chunkSize_ * height_ * chunkSize_), 0);
    chunk.topHeights.assign(static_cast<size_t>(chunkSize_ * chunkSize_), -1);
    const int seaLevel = std::clamp(static_cast<int>(std::round(static_cast<float>(height_) * 0.30f)), 2, height_ - 3);

    for (int lz = 0; lz < chunkSize_; ++lz) {
        for (int lx = 0; lx < chunkSize_; ++lx) {
            const int worldX = chunk.cx * chunkSize_ + lx;
            const int worldZ = chunk.cz * chunkSize_ + lz;
            const int baseGround = terrainHeightAt(worldX, worldZ);
            const float riverNoise = std::abs(hashNoise(static_cast<float>(worldX) * 0.115f + 173.0f,
                                                        static_cast<float>(worldZ) * 0.115f - 211.0f));
            const float riverMask = std::clamp((0.18f - riverNoise) / 0.18f, 0.0f, 1.0f);
            const int riverDepth = static_cast<int>(std::round(riverMask * 10.0f));
            int ground = std::clamp(baseGround - riverDepth, 1, height_ - 3);

            // Keep ocean/coast floor irregular instead of flattening to a single band.
            if (ground < seaLevel) {
                const float seabedNoise = hashNoise(static_cast<float>(worldX) * 0.43f - 91.0f,
                                                    static_cast<float>(worldZ) * 0.43f + 57.0f) * 3.0f +
                                          hashNoise(static_cast<float>(worldX) * 0.17f + 13.0f,
                                                    static_cast<float>(worldZ) * 0.17f - 29.0f) * 1.5f;
                ground = std::clamp(ground + static_cast<int>(std::round(seabedNoise)), 1, height_ - 3);
            }

            for (int y = 0; y <= ground; ++y) {
                chunk.blocks[static_cast<size_t>(indexInChunk(lx, y, lz))] = kVoxelGround;
            }

            const int waterTop = std::min(seaLevel, height_ - 2);
            for (int y = ground + 1; y <= waterTop; ++y) {
                chunk.blocks[static_cast<size_t>(indexInChunk(lx, y, lz))] = kVoxelWater;
            }

            const int topY = (waterTop > ground) ? waterTop : ground;
            chunk.topHeights[static_cast<size_t>(lx + lz * chunkSize_)] = static_cast<int16_t>(topY);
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
    streamFillComplete_ = false;
}

void VoxelWorld::setLoadRadiusChunks(int radius) {
    loadRadiusChunks_ = std::max(1, radius);
    unloadMarginChunks_ = std::clamp(loadRadiusChunks_ / 6, 2, 12);
    streamCenterInitialized_ = false;
    streamFillComplete_ = false;
}

void VoxelWorld::setStreamingTuning(int buildBudgetPerUpdate, int unloadBudgetPerUpdate, int streamTimeBudgetMs) {
    chunkBuildBudgetPerUpdate_ = std::clamp(buildBudgetPerUpdate, 1, 128);
    chunkUnloadBudgetPerUpdate_ = std::clamp(unloadBudgetPerUpdate, 1, 256);
    streamTimeBudgetMs_ = std::clamp(streamTimeBudgetMs, 1, 20);
}

void VoxelWorld::updateStreaming(const Vec3& playerPosition, float voxelSize, float cameraYaw) {
    (void)cameraYaw;

    const int cellX = static_cast<int>(std::floor(playerPosition.x / voxelSize));
    const int cellZ = static_cast<int>(std::floor(playerPosition.z / voxelSize));
    const int centerCx = floorDiv(cellX, chunkSize_);
    const int centerCz = floorDiv(cellZ, chunkSize_);
    const bool centerChanged = !streamCenterInitialized_ || centerCx != lastStreamCenterCx_ || centerCz != lastStreamCenterCz_;
    if (centerChanged) {
        streamFillComplete_ = false;
    } else if (streamFillComplete_) {
        return;
    }
    lastStreamCenterCx_ = centerCx;
    lastStreamCenterCz_ = centerCz;
    streamCenterInitialized_ = true;

    const int residentRadius = std::max(1, loadRadiusChunks_);
    const int keepRadius = residentRadius + std::max(1, unloadMarginChunks_);
    std::unordered_set<int64_t> keep;
    keep.reserve(static_cast<size_t>((keepRadius * 2 + 1) * (keepRadius * 2 + 1)));
    struct MissingChunk {
        int cx = 0;
        int cz = 0;
        float distSq = 0.0f;
    };
    std::vector<MissingChunk> missing;
    missing.reserve(static_cast<size_t>((residentRadius * 2 + 1) * (residentRadius * 2 + 1)));
    const auto streamBudgetStart = std::chrono::steady_clock::now();
    const auto streamTimeBudget = std::chrono::milliseconds(streamTimeBudgetMs_);

    for (int dz = -keepRadius; dz <= keepRadius; ++dz) {
        for (int dx = -keepRadius; dx <= keepRadius; ++dx) {
            const int chebyshevDist = std::max(std::abs(dx), std::abs(dz));
            if (chebyshevDist > keepRadius) {
                continue;
            }

            const int cx = centerCx + dx;
            const int cz = centerCz + dz;
            const int64_t key = chunkKey(cx, cz);
            keep.insert(key);
            if (chebyshevDist <= residentRadius && chunks_.find(key) == chunks_.end()) {
                const float distSq = static_cast<float>(dx * dx + dz * dz);
                missing.push_back(MissingChunk{cx, cz, distSq});
            }
        }
    }

    if (!missing.empty()) {
        std::sort(missing.begin(), missing.end(),
                  [](const MissingChunk& a, const MissingChunk& b) { return a.distSq < b.distSq; });
        int built = 0;
        const int maxBuild = std::min(static_cast<int>(missing.size()), chunkBuildBudgetPerUpdate_);
        for (int i = 0; i < maxBuild; ++i) {
            ensureChunk(missing[static_cast<size_t>(i)].cx, missing[static_cast<size_t>(i)].cz);
            ++built;
            if (std::chrono::steady_clock::now() - streamBudgetStart > streamTimeBudget) {
                break;
            }
        }
        streamFillComplete_ = (built >= static_cast<int>(missing.size()));
    } else {
        streamFillComplete_ = true;
    }

    int unloaded = 0;
    for (auto it = chunks_.begin(); it != chunks_.end() && unloaded < chunkUnloadBudgetPerUpdate_;) {
        if (keep.find(it->first) == keep.end()) {
            it = chunks_.erase(it);
            ++unloaded;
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

bool VoxelWorld::hasChunkDataAt(int x, int z) const {
    const int cx = floorDiv(x, chunkSize_);
    const int cz = floorDiv(z, chunkSize_);
    const int64_t key = chunkKey(cx, cz);
    return chunks_.find(key) != chunks_.end();
}

int VoxelWorld::columnTop(int x, int z) const {
    const int cx = floorDiv(x, chunkSize_);
    const int cz = floorDiv(z, chunkSize_);
    const int lx = positiveMod(x, chunkSize_);
    const int lz = positiveMod(z, chunkSize_);

    const int64_t key = chunkKey(cx, cz);
    auto it = chunks_.find(key);
    if (it == chunks_.end()) {
        return -1;
    }
    return static_cast<int>(it->second.topHeights[static_cast<size_t>(lx + lz * chunkSize_)]);
}

int VoxelWorld::solidColumnTop(int x, int z) const {
    const int top = columnTop(x, z);
    if (top < 0) {
        return -1;
    }
    for (int y = top; y >= 0; --y) {
        if (voxelAt(x, y, z) == kVoxelGround) {
            return y;
        }
    }
    return -1;
}

uint8_t VoxelWorld::voxelAt(int x, int y, int z) const {
    if (y < 0 || y >= height_) {
        return kVoxelAir;
    }

    const int cx = floorDiv(x, chunkSize_);
    const int cz = floorDiv(z, chunkSize_);
    const int lx = positiveMod(x, chunkSize_);
    const int lz = positiveMod(z, chunkSize_);

    const int64_t key = chunkKey(cx, cz);
    auto it = chunks_.find(key);
    if (it == chunks_.end()) {
        return kVoxelAir;
    }

    return it->second.blocks[static_cast<size_t>(indexInChunk(lx, y, lz))];
}

bool VoxelWorld::isSolid(int x, int y, int z) const {
    if (y < 0) {
        return true;
    }
    return voxelAt(x, y, z) == kVoxelGround;
}

} // namespace hyxel
