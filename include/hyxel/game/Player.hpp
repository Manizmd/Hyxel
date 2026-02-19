#pragma once

#include "hyxel/math/Vec3.hpp"

namespace hyxel {

struct Player {
    Vec3 position{8.0f, 8.0f, 8.0f};
    float yaw = 0.0f;
    float pitch = 0.0f;
};

} // namespace hyxel
