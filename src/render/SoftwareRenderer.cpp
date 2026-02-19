#include "hyxel/render/SoftwareRenderer.hpp"

#include <algorithm>
#include <cmath>

namespace hyxel {

SoftwareRenderer::SoftwareRenderer(SDL_Renderer* renderer, int renderWidth, int renderHeight, float voxelSize)
    : renderer_(renderer), renderWidth_(renderWidth), renderHeight_(renderHeight), fovY_(1.0472f), voxelSize_(voxelSize), pixelStep_(2) {}

void SoftwareRenderer::drawPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b) const {
    SDL_SetRenderDrawColor(renderer_, r, g, b, 255);
    SDL_Rect px{x, y, pixelStep_, pixelStep_};
    SDL_RenderFillRect(renderer_, &px);
}

bool SoftwareRenderer::castRay(const VoxelWorld& world, const Vec3& origin, const Vec3& direction, float maxDistance,
                               float& outDistance, Vec3& outNormal) const {
    int mapX = static_cast<int>(std::floor(origin.x));
    int mapY = static_cast<int>(std::floor(origin.y));
    int mapZ = static_cast<int>(std::floor(origin.z));

    const float rayDirX = direction.x;
    const float rayDirY = direction.y;
    const float rayDirZ = direction.z;

    const float deltaDistX = (std::fabs(rayDirX) < 1e-6f) ? 1e30f : std::fabs(1.0f / rayDirX);
    const float deltaDistY = (std::fabs(rayDirY) < 1e-6f) ? 1e30f : std::fabs(1.0f / rayDirY);
    const float deltaDistZ = (std::fabs(rayDirZ) < 1e-6f) ? 1e30f : std::fabs(1.0f / rayDirZ);

    int stepX = rayDirX < 0.0f ? -1 : 1;
    int stepY = rayDirY < 0.0f ? -1 : 1;
    int stepZ = rayDirZ < 0.0f ? -1 : 1;

    float sideDistX = rayDirX < 0.0f ? (origin.x - static_cast<float>(mapX)) * deltaDistX
                                     : (static_cast<float>(mapX + 1) - origin.x) * deltaDistX;
    float sideDistY = rayDirY < 0.0f ? (origin.y - static_cast<float>(mapY)) * deltaDistY
                                     : (static_cast<float>(mapY + 1) - origin.y) * deltaDistY;
    float sideDistZ = rayDirZ < 0.0f ? (origin.z - static_cast<float>(mapZ)) * deltaDistZ
                                     : (static_cast<float>(mapZ + 1) - origin.z) * deltaDistZ;

    float distance = 0.0f;
    int steps = 0;
    constexpr int kMaxRaySteps = 220;
    while (distance < maxDistance) {
        if (++steps > kMaxRaySteps) {
            break;
        }

        if (world.isSolid(mapX, mapY, mapZ)) {
            outDistance = distance;
            return true;
        }

        if (sideDistX < sideDistY && sideDistX < sideDistZ) {
            mapX += stepX;
            distance = sideDistX;
            sideDistX += deltaDistX;
            outNormal = {-static_cast<float>(stepX), 0.0f, 0.0f};
        } else if (sideDistY < sideDistZ) {
            mapY += stepY;
            distance = sideDistY;
            sideDistY += deltaDistY;
            outNormal = {0.0f, -static_cast<float>(stepY), 0.0f};
        } else {
            mapZ += stepZ;
            distance = sideDistZ;
            sideDistZ += deltaDistZ;
            outNormal = {0.0f, 0.0f, -static_cast<float>(stepZ)};
        }

        if (mapY < 0 || mapY >= world.height()) {
            break;
        }
    }

    return false;
}

void SoftwareRenderer::render(const VoxelWorld& world, const Player& player) {
    const float aspect = static_cast<float>(renderWidth_) / static_cast<float>(renderHeight_);
    const float tanHalfFovY = std::tan(fovY_ * 0.5f);

    const float cosYaw = std::cos(player.yaw);
    const float sinYaw = std::sin(player.yaw);
    const float cosPitch = std::cos(player.pitch);
    const float sinPitch = std::sin(player.pitch);
    const Vec3 worldUp{0.0f, 1.0f, 0.0f};
    const Vec3 forward = normalize({sinYaw * cosPitch, sinPitch, cosYaw * cosPitch});
    const Vec3 right = normalize(cross(forward, worldUp));
    const Vec3 up = normalize(cross(right, forward));

    const float invVoxelSize = 1.0f / voxelSize_;
    const Vec3 voxelOrigin = player.position * invVoxelSize;

    for (int y = 0; y < renderHeight_; y += pixelStep_) {
        for (int x = 0; x < renderWidth_; x += pixelStep_) {
            const float ndcX = (2.0f * static_cast<float>(x) / static_cast<float>(renderWidth_) - 1.0f) * aspect;
            const float ndcY = 1.0f - 2.0f * static_cast<float>(y) / static_cast<float>(renderHeight_);

            const float px = ndcX * tanHalfFovY;
            const float py = ndcY * tanHalfFovY;
            Vec3 rayDir = normalize(forward + right * px + up * py);

            float hitDistance = 0.0f;
            Vec3 hitNormal{0.0f, 1.0f, 0.0f};

            if (castRay(world, voxelOrigin, rayDir, 24.0f * invVoxelSize, hitDistance, hitNormal)) {
                hitDistance *= voxelSize_;
                const float fog = std::clamp(1.0f - hitDistance / 20.0f, 0.12f, 1.0f);
                const float sun = std::clamp(dot(normalize(hitNormal), normalize(Vec3{0.5f, 1.0f, 0.2f})), 0.2f, 1.0f);
                const float light = fog * sun;

                const uint8_t r = static_cast<uint8_t>(30.0f + 100.0f * light);
                const uint8_t g = static_cast<uint8_t>(70.0f + 130.0f * light);
                const uint8_t b = static_cast<uint8_t>(35.0f + 80.0f * light);
                drawPixel(x, y, r, g, b);
            } else {
                const float t = static_cast<float>(y) / static_cast<float>(renderHeight_);
                const uint8_t r = static_cast<uint8_t>(20.0f + 20.0f * t);
                const uint8_t g = static_cast<uint8_t>(50.0f + 60.0f * t);
                const uint8_t b = static_cast<uint8_t>(90.0f + 80.0f * t);
                drawPixel(x, y, r, g, b);
            }
        }
    }
}

} // namespace hyxel
