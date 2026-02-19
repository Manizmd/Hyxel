#include "hyxel/world/VoxelWorld.hpp"

#include <algorithm>
#include <cmath>

namespace hyxel {

VoxelWorld::VoxelWorld(int width, int height, int depth)
    : width_(width), height_(height), depth_(depth), blocks_(static_cast<size_t>(width * height * depth), 0) {}

int VoxelWorld::index(int x, int y, int z) const {
    return x + y * width_ + z * width_ * height_;
}

bool VoxelWorld::isSolid(int x, int y, int z) const {
    if (x < 0 || y < 0 || z < 0 || x >= width_ || y >= height_ || z >= depth_) {
        return false;
    }
    return blocks_[static_cast<size_t>(index(x, y, z))] != 0;
}

void VoxelWorld::generateTerrain() {
    std::fill(blocks_.begin(), blocks_.end(), 0);

    for (int x = 0; x < width_; ++x) {
        for (int z = 0; z < depth_; ++z) {
            const float waveA = std::sin(static_cast<float>(x) * 0.23f) * 2.0f;
            const float waveB = std::cos(static_cast<float>(z) * 0.19f) * 2.0f;
            const int ground = std::clamp(4 + static_cast<int>(waveA + waveB), 1, height_ - 1);

            for (int y = 0; y <= ground; ++y) {
                blocks_[static_cast<size_t>(index(x, y, z))] = 1;
            }

            // Sparse pillars to make the world feel more 3D.
            if ((x + z) % 13 == 0 && ground + 3 < height_) {
                blocks_[static_cast<size_t>(index(x, ground + 1, z))] = 1;
                blocks_[static_cast<size_t>(index(x, ground + 2, z))] = 1;
                blocks_[static_cast<size_t>(index(x, ground + 3, z))] = 1;
            }
        }
    }
}

} // namespace hyxel
