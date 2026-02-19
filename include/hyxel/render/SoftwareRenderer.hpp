#pragma once

#include <SDL2/SDL.h>

#include "hyxel/game/Player.hpp"
#include "hyxel/world/VoxelWorld.hpp"

namespace hyxel {

class SoftwareRenderer {
  public:
    SoftwareRenderer(SDL_Renderer* renderer, int renderWidth, int renderHeight, float voxelSize);

    void render(const VoxelWorld& world, const Player& player);

  private:
    SDL_Renderer* renderer_;
    int renderWidth_;
    int renderHeight_;
    float fovY_;
    float voxelSize_;
    int pixelStep_;

    bool castRay(const VoxelWorld& world, const Vec3& origin, const Vec3& direction, float maxDistance,
                 float& outDistance, Vec3& outNormal) const;
    void drawPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b) const;
};

} // namespace hyxel
