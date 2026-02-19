#pragma once

#include <cstdint>
#include <vector>

namespace hyxel {

class VoxelWorld {
  public:
    VoxelWorld(int width, int height, int depth);

    void generateTerrain();
    bool isSolid(int x, int y, int z) const;
    int width() const { return width_; }
    int height() const { return height_; }
    int depth() const { return depth_; }

  private:
    int width_;
    int height_;
    int depth_;
    std::vector<uint8_t> blocks_;

    int index(int x, int y, int z) const;
};

} // namespace hyxel
