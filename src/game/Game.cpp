#include "hyxel/game/Game.hpp"

#include <SDL2/SDL_opengl.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

#ifndef GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX
#define GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX 0x9048
#endif
#ifndef GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX
#define GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX 0x9049
#endif

namespace hyxel {

namespace {

constexpr float kBlockSize = 0.015f;
constexpr float kPlayerRadius = 0.018f;
constexpr float kStandHeight = 1.10f;
constexpr float kCrouchHeight = 0.78f;
constexpr float kStandEyeHeight = 0.98f;
constexpr float kCrouchEyeHeight = 0.64f;
constexpr float kMoveSpeed = 0.92f;
constexpr float kCrouchMoveSpeed = 0.58f;
constexpr float kNoClipSpeed = 2.2f;
constexpr float kNoClipBoostMultiplier = 2.1f;
constexpr float kJumpSpeed = 1.15f;
constexpr float kGravity = 2.6f;
constexpr float kMaxFallSpeed = 3.8f;
constexpr float kLegTurnStartDegrees = 28.0f;
constexpr float kLegTurnAlignSpeed = 6.0f;
constexpr float kBreathBaseRateHz = 0.85f;
constexpr float kCrouchAnimDrop = 0.18f;
constexpr float kCrouchAnimEase = 10.0f;
constexpr int kClimbStepVoxels = 6;
constexpr uint16_t kLocalPort = 25565;

struct NetPlayerPacket {
    float x;
    float y;
    float z;
    float feetY;
    float yaw;
    float pitch;
    float moveSpeed;
    float frameMoveSpeed;
    float footDirX;
    float footDirY;
    float footDirZ;
    float legFacingX;
    float legFacingY;
    float legFacingZ;
    float legPhase;
    float turnStepPhase;
    uint8_t grounded;
    uint8_t crouched;
    char name[16];
};

bool projectToScreen(const Vec3& worldPos, const Player& camera, int w, int h, float& outX, float& outY) {
    if (w <= 0 || h <= 0) {
        return false;
    }
    const Vec3 rel = worldPos - camera.position;
    const float cosYaw = std::cos(-camera.yaw);
    const float sinYaw = std::sin(-camera.yaw);
    const float x1 = cosYaw * rel.x - sinYaw * rel.z;
    const float z1 = sinYaw * rel.x + cosYaw * rel.z;
    const float cosPitch = std::cos(-camera.pitch);
    const float sinPitch = std::sin(-camera.pitch);
    const float y2 = cosPitch * rel.y + sinPitch * z1;
    const float z2 = -sinPitch * rel.y + cosPitch * z1;

    const float nearPlane = 0.05f;
    if (z2 >= -nearPlane) {
        return false;
    }
    const float fovY = 1.0f;
    const float aspect = static_cast<float>(w) / static_cast<float>(h);
    const float f = 1.0f / std::tan(fovY * 0.5f);
    const float wClip = -z2;
    const float xNdc = (x1 * f / aspect) / wClip;
    const float yNdc = (y2 * f) / wClip;
    if (xNdc < -1.2f || xNdc > 1.2f || yNdc < -1.2f || yNdc > 1.2f) {
        return false;
    }
    outX = (xNdc * 0.5f + 0.5f) * static_cast<float>(w);
    outY = (1.0f - (yNdc * 0.5f + 0.5f)) * static_cast<float>(h);
    return true;
}

void multiplyMatVec(const float m[16], const float v[4], float out[4]) {
    out[0] = m[0] * v[0] + m[4] * v[1] + m[8] * v[2] + m[12] * v[3];
    out[1] = m[1] * v[0] + m[5] * v[1] + m[9] * v[2] + m[13] * v[3];
    out[2] = m[2] * v[0] + m[6] * v[1] + m[10] * v[2] + m[14] * v[3];
    out[3] = m[3] * v[0] + m[7] * v[1] + m[11] * v[2] + m[15] * v[3];
}

bool projectToScreenWithMatrices(const Vec3& worldPos, const float proj[16], const float mv[16],
                                 int w, int h, float& outX, float& outY) {
    if (w <= 0 || h <= 0) {
        return false;
    }
    const float v[4] = {worldPos.x, worldPos.y, worldPos.z, 1.0f};
    float eye[4];
    float clip[4];
    multiplyMatVec(mv, v, eye);
    multiplyMatVec(proj, eye, clip);
    if (std::fabs(clip[3]) < 1e-6f) {
        return false;
    }
    const float ndcX = clip[0] / clip[3];
    const float ndcY = clip[1] / clip[3];
    const float ndcZ = clip[2] / clip[3];
    if (ndcZ < -1.0f || ndcZ > 1.0f) {
        return false;
    }
    outX = (ndcX * 0.5f + 0.5f) * static_cast<float>(w);
    outY = (1.0f - (ndcY * 0.5f + 0.5f)) * static_cast<float>(h);
    return true;
}

std::string defaultPlayerName() {
    const char* name = std::getenv("HYXEL_PLAYER_NAME");
    if (name == nullptr || name[0] == '\0') {
        name = std::getenv("USER");
    }
    if (name == nullptr || name[0] == '\0') {
        name = std::getenv("USERNAME");
    }
    if (name == nullptr || name[0] == '\0') {
        return "PLAYER";
    }
    std::string result{name};
    constexpr std::size_t kMaxNameLength = 16;
    if (result.size() > kMaxNameLength) {
        result.resize(kMaxNameLength);
    }
    return result;
}

std::array<uint8_t, 7> glyphFor(char c) {
    switch (static_cast<unsigned char>(std::toupper(c))) {
        case '0': return {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E};
        case '1': return {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E};
        case '2': return {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F};
        case '3': return {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E};
        case '4': return {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02};
        case '5': return {0x1F, 0x10, 0x10, 0x1E, 0x01, 0x01, 0x1E};
        case '6': return {0x0E, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x0E};
        case '7': return {0x1F, 0x01, 0x01, 0x02, 0x04, 0x04, 0x04};
        case '8': return {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E};
        case '9': return {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x0E};
        case 'A': return {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
        case 'B': return {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E};
        case 'C': return {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E};
        case 'D': return {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E};
        case 'E': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
        case 'F': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10};
        case 'G': return {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0E};
        case 'H': return {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
        case 'I': return {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x1F};
        case 'J': return {0x1F, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C};
        case 'K': return {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11};
        case 'L': return {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F};
        case 'M': return {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11};
        case 'N': return {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11};
        case 'O': return {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
        case 'P': return {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10};
        case 'Q': return {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D};
        case 'R': return {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11};
        case 'S': return {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E};
        case 'T': return {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
        case 'U': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
        case 'V': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04};
        case 'W': return {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A};
        case 'X': return {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11};
        case 'Y': return {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04};
        case 'Z': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F};
        case ':': return {0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00};
        case ' ': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        default: return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    }
}

int readProcessRssMb() {
    std::ifstream statm("/proc/self/statm");
    long totalPages = 0;
    long residentPages = 0;
    if (!(statm >> totalPages >> residentPages) || residentPages <= 0) {
        return -1;
    }
    const long pageSize = sysconf(_SC_PAGESIZE);
    if (pageSize <= 0) {
        return -1;
    }
    const long long bytes = static_cast<long long>(residentPages) * static_cast<long long>(pageSize);
    return static_cast<int>(bytes / (1024LL * 1024LL));
}

bool readSystemRamMb(int& usedMb, int& totalMb) {
    std::ifstream meminfo("/proc/meminfo");
    if (!meminfo) {
        return false;
    }

    std::string key;
    long long valueKb = 0;
    std::string unit;
    long long totalKb = -1;
    long long availKb = -1;
    while (meminfo >> key >> valueKb >> unit) {
        if (key == "MemTotal:") {
            totalKb = valueKb;
        } else if (key == "MemAvailable:") {
            availKb = valueKb;
        }
        if (totalKb >= 0 && availKb >= 0) {
            break;
        }
    }
    if (totalKb <= 0 || availKb < 0) {
        return false;
    }

    totalMb = static_cast<int>(totalKb / 1024);
    usedMb = static_cast<int>((totalKb - availKb) / 1024);
    return true;
}

bool readCpuPercents(int& outSystemPct, int& outProcessPct) {
    outSystemPct = -1;
    outProcessPct = -1;

    std::ifstream stat("/proc/stat");
    if (!stat) {
        return false;
    }

    std::string cpuLabel;
    long long user = 0;
    long long nice = 0;
    long long system = 0;
    long long idle = 0;
    long long iowait = 0;
    long long irq = 0;
    long long softirq = 0;
    long long steal = 0;
    if (!(stat >> cpuLabel >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal)) {
        return false;
    }

    std::ifstream procStat("/proc/self/stat");
    if (!procStat) {
        return false;
    }
    std::string procLine;
    std::getline(procStat, procLine);
    const std::size_t rparen = procLine.rfind(')');
    if (rparen == std::string::npos || rparen + 2 >= procLine.size()) {
        return false;
    }
    std::istringstream tail(procLine.substr(rparen + 2));
    std::vector<std::string> fields;
    fields.reserve(64);
    std::string tok;
    while (tail >> tok) {
        fields.push_back(tok);
    }
    if (fields.size() <= 12) {
        return false;
    }
    const long long procUtime = std::atoll(fields[11].c_str());
    const long long procStime = std::atoll(fields[12].c_str());
    const long long procTotal = procUtime + procStime;

    const long long idleAll = idle + iowait;
    const long long total = user + nice + system + idle + iowait + irq + softirq + steal;

    static long long prevIdleAll = -1;
    static long long prevTotal = -1;
    static long long prevProcTotal = -1;
    if (prevIdleAll < 0 || prevTotal < 0 || prevProcTotal < 0) {
        prevIdleAll = idleAll;
        prevTotal = total;
        prevProcTotal = procTotal;
        return false;
    }

    const long long deltaIdle = idleAll - prevIdleAll;
    const long long deltaTotal = total - prevTotal;
    const long long deltaProc = procTotal - prevProcTotal;
    prevIdleAll = idleAll;
    prevTotal = total;
    prevProcTotal = procTotal;
    if (deltaTotal <= 0) {
        return false;
    }

    const float busy = 1.0f - static_cast<float>(deltaIdle) / static_cast<float>(deltaTotal);
    outSystemPct = std::clamp(static_cast<int>(std::round(busy * 100.0f)), 0, 100);
    const float procPct = static_cast<float>(deltaProc) / static_cast<float>(deltaTotal) * 100.0f;
    outProcessPct = std::clamp(static_cast<int>(std::round(procPct)), 0, 100);
    return true;
}

int readGpuBusyPercent() {
    int sysfsZeroFallback = -1;
    for (int card = 0; card < 8; ++card) {
        const std::string cardPath = "/sys/class/drm/card" + std::to_string(card) + "/";
        const std::string devicePath = cardPath + "device/";
        for (const std::string& path : {
                 devicePath + "gpu_busy_percent",
                 devicePath + "busy_percent",
                 cardPath + "gt_busy_percent",
                 cardPath + "engine/rcs0/busy_percent",
             }) {
            std::ifstream in(path);
            int value = -1;
            if (in >> value && value >= 0 && value <= 100) {
                if (value > 0) {
                    return value;
                }
                sysfsZeroFallback = 0;
            }
        }
    }
    return sysfsZeroFallback;
}

void queryGpuMemoryMb(int& outUsedMb, int& outTotalMb) {
    outUsedMb = -1;
    outTotalMb = -1;
    const char* ext = reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    if (!ext) {
        return;
    }
    const std::string extensions(ext);
    if (extensions.find("GL_NVX_gpu_memory_info") == std::string::npos) {
        return;
    }

    GLint totalKb = 0;
    GLint availKb = 0;
    glGetIntegerv(GL_GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX, &totalKb);
    glGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &availKb);
    if (totalKb <= 0 || availKb < 0) {
        return;
    }
    outTotalMb = totalKb / 1024;
    outUsedMb = std::max(0, (totalKb - availKb) / 1024);
}

void formatBytesAuto(long long bytes, char* out, size_t outSize) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    if (value >= 100.0 || unit == 0) {
        std::snprintf(out, outSize, "%.0f%s", value, units[unit]);
    } else if (value >= 10.0) {
        std::snprintf(out, outSize, "%.1f%s", value, units[unit]);
    } else {
        std::snprintf(out, outSize, "%.2f%s", value, units[unit]);
    }
}

void formatBytesReadable(long long bytes, char* out, size_t outSize) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    std::snprintf(out, outSize, "%.1f %s", value, units[unit]);
}

float sampleSurfaceY(const VoxelWorld& world, float blockSize, float x, float z, float fallbackFeetY) {
    const float invBlockSize = 1.0f / blockSize;
    const int vx = static_cast<int>(std::floor(x * invBlockSize));
    const int vz = static_cast<int>(std::floor(z * invBlockSize));
    if (!world.hasChunkDataAt(vx, vz)) {
        return fallbackFeetY;
    }
    const int top = world.solidColumnTop(vx, vz);
    if (top < 0) {
        return fallbackFeetY;
    }
    return static_cast<float>(top + 1) * blockSize;
}

bool sampleFootprintGroundY(const VoxelWorld& world, float blockSize, float x, float z, float radius, float& outGroundY) {
    const float invBlockSize = 1.0f / blockSize;
    const int cx = static_cast<int>(std::floor(x * invBlockSize));
    const int cz = static_cast<int>(std::floor(z * invBlockSize));
    if (!world.hasChunkDataAt(cx, cz)) {
        return false;
    }
    const int centerTop = world.solidColumnTop(cx, cz);
    if (centerTop < 0) {
        return false;
    }
    const float centerY = static_cast<float>(centerTop + 1) * blockSize;

    // Prefer center support; allow nearby slightly higher support (small step only).
    float chosenY = centerY;
    const float maxStepUp = blockSize * 1.30f;
    const std::array<Vec3, 4> corners{
        Vec3{x - radius, 0.0f, z - radius},
        Vec3{x + radius, 0.0f, z - radius},
        Vec3{x - radius, 0.0f, z + radius},
        Vec3{x + radius, 0.0f, z + radius},
    };
    for (const Vec3& s : corners) {
        const int vx = static_cast<int>(std::floor(s.x * invBlockSize));
        const int vz = static_cast<int>(std::floor(s.z * invBlockSize));
        if (!world.hasChunkDataAt(vx, vz)) {
            continue;
        }
        const int top = world.solidColumnTop(vx, vz);
        if (top < 0) {
            continue;
        }
        const float gy = static_cast<float>(top + 1) * blockSize;
        if (gy > chosenY && (gy - centerY) <= maxStepUp) {
            chosenY = gy;
        }
    }
    outGroundY = chosenY;
    return true;
}

void drawOrientedBox(const Vec3& center, const Vec3& axisX, const Vec3& axisY, const Vec3& axisZ, float hx, float hy, float hz) {
    const Vec3 vx = axisX * hx;
    const Vec3 vy = axisY * hy;
    const Vec3 vz = axisZ * hz;

    const Vec3 p000 = center - vx - vy - vz;
    const Vec3 p001 = center - vx - vy + vz;
    const Vec3 p010 = center - vx + vy - vz;
    const Vec3 p011 = center - vx + vy + vz;
    const Vec3 p100 = center + vx - vy - vz;
    const Vec3 p101 = center + vx - vy + vz;
    const Vec3 p110 = center + vx + vy - vz;
    const Vec3 p111 = center + vx + vy + vz;

    glBegin(GL_QUADS);
    glVertex3f(p001.x, p001.y, p001.z); glVertex3f(p101.x, p101.y, p101.z); glVertex3f(p111.x, p111.y, p111.z); glVertex3f(p011.x, p011.y, p011.z);
    glVertex3f(p100.x, p100.y, p100.z); glVertex3f(p000.x, p000.y, p000.z); glVertex3f(p010.x, p010.y, p010.z); glVertex3f(p110.x, p110.y, p110.z);
    glVertex3f(p000.x, p000.y, p000.z); glVertex3f(p001.x, p001.y, p001.z); glVertex3f(p011.x, p011.y, p011.z); glVertex3f(p010.x, p010.y, p010.z);
    glVertex3f(p101.x, p101.y, p101.z); glVertex3f(p100.x, p100.y, p100.z); glVertex3f(p110.x, p110.y, p110.z); glVertex3f(p111.x, p111.y, p111.z);
    glVertex3f(p010.x, p010.y, p010.z); glVertex3f(p011.x, p011.y, p011.z); glVertex3f(p111.x, p111.y, p111.z); glVertex3f(p110.x, p110.y, p110.z);
    glVertex3f(p001.x, p001.y, p001.z); glVertex3f(p000.x, p000.y, p000.z); glVertex3f(p100.x, p100.y, p100.z); glVertex3f(p101.x, p101.y, p101.z);
    glEnd();
}

void drawSegmentBox(const Vec3& a, const Vec3& b, const Vec3& sideHint, float hx, float hz) {
    const Vec3 axisY = normalize(b - a);
    Vec3 axisX = normalize(cross(sideHint, axisY));
    if (length(axisX) < 1e-4f) {
        axisX = normalize(cross(Vec3{0.0f, 1.0f, 0.0f}, axisY));
    }
    if (length(axisX) < 1e-4f) {
        axisX = Vec3{1.0f, 0.0f, 0.0f};
    }
    Vec3 axisZ = normalize(cross(axisY, axisX));
    if (length(axisZ) < 1e-4f) {
        axisZ = Vec3{0.0f, 0.0f, 1.0f};
    }
    const Vec3 center = (a + b) * 0.5f;
    const float hy = std::max(0.0001f, length(b - a) * 0.5f);
    drawOrientedBox(center, axisX, axisY, axisZ, hx, hy, hz);
}

float angleDelta(float from, float to) {
    constexpr float kPi = 3.1415926535f;
    float d = std::fmod(to - from, 2.0f * kPi);
    if (d > kPi) {
        d -= 2.0f * kPi;
    } else if (d < -kPi) {
        d += 2.0f * kPi;
    }
    return d;
}

class BodyRenderer {
  public:
    static void drawTorsoAndHead(const Vec3& basePos, float breathBodyYOffset, float crouchAmount,
                                 const Vec3& torsoRight, const Vec3& up, const Vec3& torsoForward,
                                 float headYaw, float headPitch) {
        const float crouchDrop = kCrouchAnimDrop * crouchAmount;
        const float torsoY = basePos.y + 0.74f + breathBodyYOffset - crouchDrop * 1.05f;
        const float torsoHalfHeight = 0.16f;
        const float torsoHalfW = 0.072f;
        const float torsoHalfD = 0.046f;
        const float bend = std::clamp(crouchAmount, 0.0f, 1.0f) * 0.35f;

        glColor3f(0.82f, 0.24f, 0.24f);
        const Vec3 lowerCenter{basePos.x, torsoY - torsoHalfHeight * 0.35f, basePos.z};
        drawOrientedBox(lowerCenter, torsoRight, up, torsoForward, torsoHalfW, torsoHalfHeight * 0.65f, torsoHalfD);

        const Vec3 upperPivot{basePos.x, torsoY + torsoHalfHeight * 0.10f, basePos.z};
        const Vec3 bendForward = normalize(torsoForward * std::cos(bend) + up * -std::sin(bend));
        const Vec3 bendUp = normalize(cross(torsoRight, bendForward));
        const Vec3 upperCenter = upperPivot + bendUp * (torsoHalfHeight * 0.45f);
        drawOrientedBox(upperCenter, torsoRight, bendUp, bendForward, torsoHalfW, torsoHalfHeight * 0.55f, torsoHalfD);

        glColor3f(0.90f, 0.78f, 0.66f);
        const Vec3 neckBase = upperCenter + bendUp * (torsoHalfHeight * 0.55f);
        const Vec3 neckTop = neckBase + bendUp * 0.065f;
        drawSegmentBox(neckBase, neckTop, torsoRight, 0.018f, 0.018f);

        const Vec3 headLookForward = normalize(Vec3{
            -std::sin(headYaw) * std::cos(headPitch),
            std::sin(headPitch),
            -std::cos(headYaw) * std::cos(headPitch),
        });
        Vec3 headRight = normalize(cross(headLookForward, up));
        if (length(headRight) < 1e-4f) {
            headRight = torsoRight;
        }
        Vec3 headUp = normalize(cross(headRight, headLookForward));
        if (length(headUp) < 1e-4f) {
            headUp = up;
        }
        drawOrientedBox(neckTop + headUp * 0.058f, headRight, headUp, headLookForward, 0.062f, 0.070f, 0.062f);
    }
};

} // namespace

Game::Game() : world_(64, 160, 64), renderer_(kBlockSize) {
    playerName_ = defaultPlayerName();
}

Game::~Game() {
    cleanup();
}

bool Game::initialize() {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_ACCELERATED_VISUAL, 1);

    window_ = SDL_CreateWindow("Hyxel", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 854, 480,
                               SDL_WINDOW_SHOWN | SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!window_) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        cleanup();
        return false;
    }

    glContext_ = SDL_GL_CreateContext(window_);
    if (!glContext_) {
        SDL_Log("SDL_GL_CreateContext failed: %s", SDL_GetError());
        cleanup();
        return false;
    }

    applyVsyncSetting();

    world_.generateTerrain();
    applyRenderDistanceSetting();
    setMouseCaptured(false);
    setTextInputActive(false);
    return true;
}

int Game::run() {
    uint32_t lastTicks = SDL_GetTicks();

    while (running_) {
        const uint32_t frameStartTicks = SDL_GetTicks();
        const uint32_t currentTicks = SDL_GetTicks();
        float dt = static_cast<float>(currentTicks - lastTicks) / 1000.0f;
        lastTicks = currentTicks;
        dt = std::min(dt, 0.033f);

        processInput(dt);
        update(dt);

        const uint64_t renderBegin = SDL_GetPerformanceCounter();
        render();
        const uint64_t renderEnd = SDL_GetPerformanceCounter();
        const uint64_t perfFreq = SDL_GetPerformanceFrequency();
        if (perfFreq > 0) {
            const double renderMs =
                static_cast<double>(renderEnd - renderBegin) * 1000.0 / static_cast<double>(perfFreq);
            if (renderTimeMsAvg_ <= 0.0f) {
                renderTimeMsAvg_ = static_cast<float>(renderMs);
            } else {
                renderTimeMsAvg_ = renderTimeMsAvg_ * 0.88f + static_cast<float>(renderMs) * 0.12f;
            }
            gpuUsageEstimatePct_ = std::clamp(static_cast<int>(std::lround((renderTimeMsAvg_ / 16.6f) * 100.0f)), 0, 100);
        } else {
            gpuUsageEstimatePct_ = -1;
        }

        const int fpsLimit = currentFpsLimit();
        if (fpsLimit > 0) {
            const uint32_t targetMs = static_cast<uint32_t>(std::max(1, 1000 / fpsLimit));
            const uint32_t frameMs = SDL_GetTicks() - frameStartTicks;
            if (frameMs < targetMs) {
                SDL_Delay(targetMs - frameMs);
            }
        }
    }

    return 0;
}

void Game::processInput(float dt) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            running_ = false;
            continue;
        }

        if (event.type == SDL_KEYDOWN) {
            const bool isAltEnter = (event.key.keysym.sym == SDLK_RETURN || event.key.keysym.sym == SDLK_KP_ENTER) &&
                                    ((event.key.keysym.mod & KMOD_ALT) != 0);
            if (event.key.keysym.sym == SDLK_F11 || isAltEnter) {
                toggleFullscreen();
                continue;
            }

            if (scene_ == Scene::InGame && event.key.keysym.sym == SDLK_ESCAPE) {
                network_.disconnect();
                remoteVisible_ = false;
                scene_ = Scene::MainMenu;
                setMouseCaptured(false);
                activeInput_ = InputField::None;
                setTextInputActive(false);
                continue;
            }
            if (scene_ == Scene::InGame && event.key.keysym.sym == SDLK_n) {
                noclipEnabled_ = !noclipEnabled_;
                verticalVelocity_ = 0.0f;
                isGrounded_ = false;
                continue;
            }
            if (scene_ == Scene::InGame && event.key.keysym.sym == SDLK_v) {
                firstPersonView_ = !firstPersonView_;
                continue;
            }

            if (scene_ == Scene::PlayMenu && event.key.keysym.sym == SDLK_ESCAPE) {
                scene_ = Scene::MainMenu;
                activeInput_ = InputField::None;
                setTextInputActive(false);
                continue;
            }
            if (scene_ == Scene::SettingsMenu && event.key.keysym.sym == SDLK_ESCAPE) {
                scene_ = Scene::MainMenu;
                activeInput_ = InputField::None;
                setTextInputActive(false);
                continue;
            }
            if ((scene_ == Scene::HostMenu || scene_ == Scene::JoinMenu) && event.key.keysym.sym == SDLK_ESCAPE) {
                scene_ = Scene::PlayMenu;
                activeInput_ = InputField::None;
                setTextInputActive(false);
                continue;
            }
            if (scene_ == Scene::MainMenu && activeInput_ == InputField::PlayerName && event.key.keysym.sym == SDLK_ESCAPE) {
                activeInput_ = InputField::None;
                setTextInputActive(false);
                continue;
            }

            if ((scene_ == Scene::HostMenu || scene_ == Scene::JoinMenu || scene_ == Scene::MainMenu) &&
                event.key.keysym.sym == SDLK_BACKSPACE) {
                std::string* target = nullptr;
                if (activeInput_ == InputField::PlayerName) {
                    target = &playerName_;
                } else if (activeInput_ == InputField::HostPort) {
                    target = &hostPortInput_;
                } else if (activeInput_ == InputField::JoinIp) {
                    target = &joinIpInput_;
                } else if (activeInput_ == InputField::JoinPort) {
                    target = &joinPortInput_;
                }
                if (target && !target->empty()) {
                    target->pop_back();
                }
                continue;
            }
        }

        if ((scene_ == Scene::HostMenu || scene_ == Scene::JoinMenu || scene_ == Scene::MainMenu) &&
            event.type == SDL_TEXTINPUT) {
            std::string* target = nullptr;
            if (activeInput_ == InputField::PlayerName) {
                target = &playerName_;
            } else if (activeInput_ == InputField::HostPort) {
                target = &hostPortInput_;
            } else if (activeInput_ == InputField::JoinIp) {
                target = &joinIpInput_;
            } else if (activeInput_ == InputField::JoinPort) {
                target = &joinPortInput_;
            }

            if (target) {
                for (const char* p = event.text.text; *p != '\0'; ++p) {
                    const char ch = *p;
                    if (activeInput_ == InputField::PlayerName) {
                        const unsigned char uch = static_cast<unsigned char>(ch);
                        const bool ok = std::isalnum(uch) || ch == ' ' || ch == '_' || ch == '-';
                        if (ok && target->size() < 16) {
                            target->push_back(ch);
                        }
                    } else if (activeInput_ == InputField::JoinIp) {
                        if (((ch >= '0' && ch <= '9') || ch == '.') && target->size() < 21) {
                            target->push_back(ch);
                        }
                    } else {
                        if (ch >= '0' && ch <= '9' && target->size() < 5) {
                            target->push_back(ch);
                        }
                    }
                }
            }
        }

        if (scene_ == Scene::InGame && event.type == SDL_MOUSEMOTION) {
            player_.yaw -= static_cast<float>(event.motion.xrel) * 0.0025f;
            player_.pitch -= static_cast<float>(event.motion.yrel) * 0.0020f;
            player_.pitch = std::clamp(player_.pitch, -1.52f, 1.52f);
        }
    }

    if (scene_ != Scene::InGame) {
        int mx = 0;
        int my = 0;
        int w = 1;
        int h = 1;
        SDL_GetWindowSize(window_, &w, &h);
        const Uint32 mask = SDL_GetMouseState(&mx, &my);
        const bool leftDown = (mask & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;

        if (scene_ == Scene::SettingsMenu) {
            const float sliderX = w * 0.5f - 140.0f;
            const float sliderY = h * 0.5f - 2.0f;
            const float sliderW = 280.0f;
            const float sliderH = 12.0f;
            const float t = static_cast<float>(renderDistanceChunks_ - 1) / 63.0f;
            const float knobX = sliderX + t * sliderW;
            const Button knob{knobX - 9.0f, sliderY - 6.0f, 18.0f, 24.0f, ""};
            const bool overSliderTrack = static_cast<float>(mx) >= sliderX - 8.0f &&
                                         static_cast<float>(mx) <= sliderX + sliderW + 8.0f &&
                                         static_cast<float>(my) >= sliderY - 12.0f &&
                                         static_cast<float>(my) <= sliderY + sliderH + 12.0f;
            if (leftDown && (draggingRenderDistanceSlider_ || overSliderTrack || isPointInButton(mx, my, knob))) {
                draggingRenderDistanceSlider_ = true;
                const float local = std::clamp((static_cast<float>(mx) - sliderX) / sliderW, 0.0f, 1.0f);
                const int rd = std::clamp(static_cast<int>(std::lround(1.0f + local * 63.0f)), 1, 64);
                if (rd != renderDistanceChunks_) {
                    renderDistanceChunks_ = rd;
                    applyRenderDistanceSetting();
                }
            }
            if (!leftDown) {
                draggingRenderDistanceSlider_ = false;
            }
        }

        if (leftDown && !leftMouseWasDown_) {
            if (scene_ == Scene::MainMenu) {
                Button play{w * 0.5f - 120.0f, h * 0.5f - 30.0f, 240.0f, 46.0f, "PLAY"};
                Button quit{w * 0.5f - 120.0f, h * 0.5f + 28.0f, 240.0f, 46.0f, "QUIT"};
                Button settings{w * 0.5f - 120.0f, h * 0.5f + 86.0f, 240.0f, 46.0f, "SETTINGS"};
                Button playerNameBox{24.0f, static_cast<float>(h) - 58.0f, 260.0f, 34.0f, ""};
                if (isPointInButton(mx, my, playerNameBox)) {
                    activeInput_ = InputField::PlayerName;
                    setTextInputActive(true);
                } else if (isPointInButton(mx, my, play)) {
                    scene_ = Scene::PlayMenu;
                    activeInput_ = InputField::None;
                    setTextInputActive(false);
                } else if (isPointInButton(mx, my, quit)) {
                    running_ = false;
                    activeInput_ = InputField::None;
                    setTextInputActive(false);
                } else if (isPointInButton(mx, my, settings)) {
                    scene_ = Scene::SettingsMenu;
                    activeInput_ = InputField::None;
                    setTextInputActive(false);
                } else {
                    if (activeInput_ == InputField::PlayerName) {
                        activeInput_ = InputField::None;
                        setTextInputActive(false);
                    }
                }
            } else if (scene_ == Scene::PlayMenu) {
                Button single{w * 0.5f - 140.0f, h * 0.5f - 62.0f, 280.0f, 42.0f, "SINGLE PLAYER"};
                Button quick{w * 0.5f - 140.0f, h * 0.5f - 10.0f, 280.0f, 42.0f, "QUICK LOCAL TEST"};
                Button host{w * 0.5f - 140.0f, h * 0.5f + 42.0f, 280.0f, 42.0f, "HOST"};
                Button join{w * 0.5f - 140.0f, h * 0.5f + 94.0f, 280.0f, 42.0f, "JOIN"};
                Button back{w * 0.5f - 140.0f, h * 0.5f + 146.0f, 280.0f, 42.0f, "BACK"};

                if (isPointInButton(mx, my, single)) {
                    startGame(PlayMode::SinglePlayer);
                } else if (isPointInButton(mx, my, quick)) {
                    hostPortInput_ = std::to_string(kLocalPort);
                    joinIpInput_ = "127.0.0.1";
                    joinPortInput_ = std::to_string(kLocalPort);
                    const uint16_t port = parsePortOrDefault(hostPortInput_, kLocalPort);
                    if (network_.startHost(port)) {
                        hostStatus_ = "WAITING FOR CLIENT";
                        startGame(PlayMode::Host);
                    } else {
                        hostStatus_ = network_.status();
                        scene_ = Scene::HostMenu;
                        activeInput_ = InputField::HostPort;
                        setTextInputActive(false);
                    }
                } else if (isPointInButton(mx, my, host)) {
                    scene_ = Scene::HostMenu;
                    activeInput_ = InputField::HostPort;
                    hostStatus_ = "OFFLINE";
                    setTextInputActive(true);
                } else if (isPointInButton(mx, my, join)) {
                    scene_ = Scene::JoinMenu;
                    activeInput_ = InputField::JoinIp;
                    joinStatus_ = "OFFLINE";
                    setTextInputActive(true);
                } else if (isPointInButton(mx, my, back)) {
                    scene_ = Scene::MainMenu;
                }
            } else if (scene_ == Scene::SettingsMenu) {
                Button perf{w * 0.5f - 140.0f, h * 0.5f + 62.0f, 280.0f, 42.0f, ""};
                Button vsync{w * 0.5f - 140.0f, h * 0.5f + 104.0f, 280.0f, 42.0f, ""};
                Button fpsLimit{w * 0.5f - 140.0f, h * 0.5f + 146.0f, 280.0f, 42.0f, ""};
                Button back{w * 0.5f - 140.0f, h * 0.5f + 188.0f, 280.0f, 42.0f, "BACK"};
                if (isPointInButton(mx, my, perf)) {
                    performanceMode_ = !performanceMode_;
                    applyRenderDistanceSetting();
                } else if (isPointInButton(mx, my, vsync)) {
                    vsyncEnabled_ = !vsyncEnabled_;
                    applyVsyncSetting();
                } else if (isPointInButton(mx, my, fpsLimit)) {
                    fpsLimitMode_ = (fpsLimitMode_ + 1) % 4;
                } else if (isPointInButton(mx, my, back)) {
                    scene_ = Scene::MainMenu;
                }
            } else if (scene_ == Scene::HostMenu) {
                Button start{w * 0.5f - 140.0f, h * 0.5f + 28.0f, 280.0f, 42.0f, "START HOST"};
                Button back{w * 0.5f - 140.0f, h * 0.5f + 80.0f, 280.0f, 42.0f, "BACK"};
                Button portBox{w * 0.5f - 140.0f, h * 0.5f - 26.0f, 280.0f, 42.0f, ""};

                if (isPointInButton(mx, my, portBox)) {
                    activeInput_ = InputField::HostPort;
                } else if (isPointInButton(mx, my, start)) {
                    const uint16_t port = parsePortOrDefault(hostPortInput_, kLocalPort);
                    if (network_.startHost(port)) {
                        hostStatus_ = "WAITING FOR CLIENT";
                        startGame(PlayMode::Host);
                    } else {
                        hostStatus_ = network_.status();
                    }
                } else if (isPointInButton(mx, my, back)) {
                    scene_ = Scene::PlayMenu;
                    activeInput_ = InputField::None;
                    setTextInputActive(false);
                }
            } else if (scene_ == Scene::JoinMenu) {
                Button ipBox{w * 0.5f - 140.0f, h * 0.5f - 60.0f, 280.0f, 42.0f, ""};
                Button portBox{w * 0.5f - 140.0f, h * 0.5f - 8.0f, 280.0f, 42.0f, ""};
                Button connect{w * 0.5f - 140.0f, h * 0.5f + 44.0f, 280.0f, 42.0f, "CONNECT"};
                Button back{w * 0.5f - 140.0f, h * 0.5f + 96.0f, 280.0f, 42.0f, "BACK"};

                if (isPointInButton(mx, my, ipBox)) {
                    activeInput_ = InputField::JoinIp;
                } else if (isPointInButton(mx, my, portBox)) {
                    activeInput_ = InputField::JoinPort;
                } else if (isPointInButton(mx, my, connect)) {
                    const uint16_t port = parsePortOrDefault(joinPortInput_, kLocalPort);
                    if (network_.startJoin(joinIpInput_, port)) {
                        joinStatus_ = network_.status();
                        startGame(PlayMode::Join);
                    } else {
                        joinStatus_ = network_.status();
                    }
                } else if (isPointInButton(mx, my, back)) {
                    scene_ = Scene::PlayMenu;
                    activeInput_ = InputField::None;
                    setTextInputActive(false);
                }
            }
        }
        leftMouseWasDown_ = leftDown;
        return;
    }

    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    if (noclipEnabled_) {
        const float cosPitch = std::cos(player_.pitch);
        const Vec3 forward = {-std::sin(player_.yaw) * cosPitch, std::sin(player_.pitch), -std::cos(player_.yaw) * cosPitch};
        const Vec3 right = {-std::cos(player_.yaw), 0.0f, std::sin(player_.yaw)};
        const Vec3 up{0.0f, 1.0f, 0.0f};

        Vec3 moveDir{0.0f, 0.0f, 0.0f};
        if (keys[SDL_SCANCODE_W]) {
            moveDir += forward;
        }
        if (keys[SDL_SCANCODE_S]) {
            moveDir += forward * -1.0f;
        }
        if (keys[SDL_SCANCODE_D]) {
            moveDir += right;
        }
        if (keys[SDL_SCANCODE_A]) {
            moveDir += right * -1.0f;
        }
        if (keys[SDL_SCANCODE_SPACE]) {
            moveDir += up;
        }
        if (keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_C]) {
            moveDir += up * -1.0f;
        }

        const float speedSq = moveDir.x * moveDir.x + moveDir.y * moveDir.y + moveDir.z * moveDir.z;
        if (speedSq > 0.0001f) {
            float speed = kNoClipSpeed;
            if (keys[SDL_SCANCODE_LSHIFT]) {
                speed *= kNoClipBoostMultiplier;
            }
            player_.position += normalize(moveDir) * (speed * dt);
        }

        const float minY = -2.0f;
        const float maxY = static_cast<float>(world_.height()) * kBlockSize + 2.0f;
        player_.position.y = std::clamp(player_.position.y, minY, maxY);
        return;
    }

    const bool crouchHeld = keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_C];
    if (crouchHeld) {
        isCrouching_ = true;
    } else if (isCrouching_ && hasStandingRoom(player_.position)) {
        isCrouching_ = false;
    }
    {
        const float target = isCrouching_ ? 1.0f : 0.0f;
        const float alpha = std::clamp(dt * kCrouchAnimEase, 0.0f, 1.0f);
        crouchAmount_ += (target - crouchAmount_) * alpha;
    }

    const float baseMoveSpeed = isCrouching_ ? kCrouchMoveSpeed : kMoveSpeed;

    const Vec3 forward = {-std::sin(player_.yaw), 0.0f, -std::cos(player_.yaw)};
    const Vec3 right = {-forward.z, 0.0f, forward.x};

    Vec3 moveDir{0.0f, 0.0f, 0.0f};
    if (keys[SDL_SCANCODE_W]) {
        moveDir += forward;
    }
    if (keys[SDL_SCANCODE_S]) {
        moveDir += forward * -1.0f;
    }
    if (keys[SDL_SCANCODE_D]) {
        moveDir += right;
    }
    if (keys[SDL_SCANCODE_A]) {
        moveDir += right * -1.0f;
    }

    const bool pressW = keys[SDL_SCANCODE_W];
    const bool pressS = keys[SDL_SCANCODE_S];
    localFeetRotateWithMove_ = pressW && !pressS;

    const float playerHeight = currentPlayerHeight();
    float moveSpeed = baseMoveSpeed;
    const bool movingInput = (moveDir.x * moveDir.x + moveDir.z * moveDir.z) > 0.0001f;
    if (movingInput && hasGroundContact(player_.position) && !isCrouching_) {
        const float stepPulse = std::max(0.0f, std::sin(localLegPhase_));
        moveSpeed *= (0.90f + stepPulse * 0.16f);
    }
    const bool hasHeadroomToJump = hasJumpHeadroom(player_.position, playerHeight);
    if (keys[SDL_SCANCODE_SPACE] && isGrounded_ && hasHeadroomToJump) {
        verticalVelocity_ = kJumpSpeed;
        isGrounded_ = false;
    }

    Vec3 planarMoveDir{0.0f, 0.0f, 0.0f};
    const float speedSq = moveDir.x * moveDir.x + moveDir.z * moveDir.z;
    if (speedSq > 0.0001f) {
        planarMoveDir = normalize(moveDir);
        const float moveDist = moveSpeed * dt;
        const float maxStepDist = kBlockSize * 0.5f;
        const int subSteps = std::clamp(static_cast<int>(std::ceil(moveDist / std::max(0.0001f, maxStepDist))), 1, 12);
        const float stepDt = dt / static_cast<float>(subSteps);
        const float maxStepUp = kBlockSize * static_cast<float>(kClimbStepVoxels);
        const float maxRisePerSubstep = kBlockSize * 0.65f;

        auto sampleStepTargetY = [&](const Vec3& base, const Vec3& dir, float& outTargetY) -> bool {
            const float invBlockSize = 1.0f / kBlockSize;
            const float sampleRadius = std::max(kBlockSize * 0.9f, kPlayerRadius * 0.75f);
            const std::array<float, 4> forwardScales{0.6f, 1.2f, 2.0f, 2.8f};
            float best = -1.0f;

            for (float f : forwardScales) {
                const Vec3 center = base + dir * (kPlayerRadius + f * kBlockSize);
                const std::array<Vec3, 5> samples{
                    center,
                    Vec3{center.x - sampleRadius, center.y, center.z - sampleRadius},
                    Vec3{center.x + sampleRadius, center.y, center.z - sampleRadius},
                    Vec3{center.x - sampleRadius, center.y, center.z + sampleRadius},
                    Vec3{center.x + sampleRadius, center.y, center.z + sampleRadius},
                };
                for (const Vec3& s : samples) {
                    const int vx = static_cast<int>(std::floor(s.x * invBlockSize));
                    const int vz = static_cast<int>(std::floor(s.z * invBlockSize));
                    if (!world_.hasChunkDataAt(vx, vz)) {
                        continue;
                    }
                    const int top = world_.solidColumnTop(vx, vz);
                    if (top < 0) {
                        continue;
                    }
                    const float targetY = static_cast<float>(top + 1) * kBlockSize;
                    if (targetY <= base.y + 0.0005f || targetY > base.y + maxStepUp) {
                        continue;
                    }
                    if (best < 0.0f || targetY < best) {
                        best = targetY;
                    }
                }
            }

            if (best < 0.0f) {
                return false;
            }
            outTargetY = best;
            return true;
        };

        for (int stepIndex = 0; stepIndex < subSteps; ++stepIndex) {
            const Vec3 startPos = player_.position;
            const Vec3 velocity = planarMoveDir * (moveSpeed * stepDt);
            bool blockedPlanar = false;
            bool steppedUp = false;
            bool steppedUpFinal = false;

            Vec3 tryX = player_.position;
            tryX.x += velocity.x;
            if (!collidesAt(tryX, playerHeight)) {
                player_.position.x = tryX.x;
            } else {
                blockedPlanar = true;
                const bool allowStep = verticalVelocity_ <= (kJumpSpeed * 0.25f) &&
                                       (isGrounded_ || hasGroundContact(player_.position)) &&
                                       climbCooldownTimer_ <= 0.0f;
                if (allowStep) {
                    float targetY = 0.0f;
                    Vec3 dir{velocity.x, 0.0f, 0.0f};
                    const float dirLenSq = dir.x * dir.x + dir.z * dir.z;
                    if (dirLenSq > 1e-8f && sampleStepTargetY(player_.position, normalize(dir), targetY)) {
                        const float remaining = targetY - player_.position.y;
                        const float rise = std::min(remaining, maxRisePerSubstep);
                        Vec3 raised = player_.position;
                        raised.y += rise;
                        if (!collidesAt(raised, playerHeight)) {
                            player_.position = raised;
                            verticalVelocity_ = 0.0f;
                            isGrounded_ = true;
                            steppedUp = true;
                            if (remaining <= maxRisePerSubstep + 0.0001f) {
                                climbCooldownTimer_ = climbCooldownSeconds_;
                                Vec3 nudge = player_.position + planarMoveDir * (kBlockSize * 0.05f);
                                if (!collidesAt(nudge, playerHeight)) {
                                    player_.position = nudge;
                                }
                                steppedUpFinal = true;
                            }
                        }
                    }
                }
            }
            if (steppedUpFinal) {
                if (!collidesAt(player_.position, playerHeight)) {
                    lastSafePosition_ = player_.position;
                    hasLastSafePosition_ = true;
                }
                break;
            }

            Vec3 tryZ = player_.position;
            tryZ.z += velocity.z;
            if (!collidesAt(tryZ, playerHeight)) {
                player_.position.z = tryZ.z;
            } else {
                blockedPlanar = true;
                const bool allowStep = verticalVelocity_ <= (kJumpSpeed * 0.25f) &&
                                       (isGrounded_ || hasGroundContact(player_.position)) &&
                                       climbCooldownTimer_ <= 0.0f;
                if (allowStep) {
                    float targetY = 0.0f;
                    Vec3 dir{0.0f, 0.0f, velocity.z};
                    const float dirLenSq = dir.x * dir.x + dir.z * dir.z;
                    if (dirLenSq > 1e-8f && sampleStepTargetY(player_.position, normalize(dir), targetY)) {
                        const float remaining = targetY - player_.position.y;
                        const float rise = std::min(remaining, maxRisePerSubstep);
                        Vec3 raised = player_.position;
                        raised.y += rise;
                        if (!collidesAt(raised, playerHeight)) {
                            player_.position = raised;
                            verticalVelocity_ = 0.0f;
                            isGrounded_ = true;
                            steppedUp = true;
                            if (remaining <= maxRisePerSubstep + 0.0001f) {
                                climbCooldownTimer_ = climbCooldownSeconds_;
                                Vec3 nudge = player_.position + planarMoveDir * (kBlockSize * 0.05f);
                                if (!collidesAt(nudge, playerHeight)) {
                                    player_.position = nudge;
                                }
                                steppedUpFinal = true;
                            }
                        }
                    }
                }
            }
            if (steppedUpFinal) {
                if (!collidesAt(player_.position, playerHeight)) {
                    lastSafePosition_ = player_.position;
                    hasLastSafePosition_ = true;
                }
                break;
            }

            // If axis-by-axis resolution still blocks us (common at voxel corners/diagonals),
            // try a combined planar step-up toward the intended destination.
            if (blockedPlanar) {
                Vec3 tryXZ = player_.position;
                tryXZ.x += velocity.x;
                tryXZ.z += velocity.z;
                if (!collidesAt(tryXZ, playerHeight)) {
                    player_.position = tryXZ;
                } else {
                    const bool allowStep = verticalVelocity_ <= (kJumpSpeed * 0.25f) &&
                                           (isGrounded_ || hasGroundContact(player_.position)) &&
                                           climbCooldownTimer_ <= 0.0f;
                    if (allowStep) {
                        float targetY = 0.0f;
                        const float dirLenSq = planarMoveDir.x * planarMoveDir.x + planarMoveDir.z * planarMoveDir.z;
                        if (dirLenSq > 1e-8f && sampleStepTargetY(player_.position, planarMoveDir, targetY)) {
                            const float remaining = targetY - player_.position.y;
                            const float rise = std::min(remaining, maxRisePerSubstep);
                            Vec3 raised = player_.position;
                            raised.y += rise;
                            if (!collidesAt(raised, playerHeight)) {
                                player_.position = raised;
                                verticalVelocity_ = 0.0f;
                                isGrounded_ = true;
                                steppedUp = true;
                                if (remaining <= maxRisePerSubstep + 0.0001f) {
                                    climbCooldownTimer_ = climbCooldownSeconds_;
                                    Vec3 nudge = player_.position + planarMoveDir * (kBlockSize * 0.05f);
                                    if (!collidesAt(nudge, playerHeight)) {
                                        player_.position = nudge;
                                    }
                                    steppedUpFinal = true;
                                }
                            }
                        }
                    }
                }
            }
            if (steppedUpFinal) {
                if (!collidesAt(player_.position, playerHeight)) {
                    lastSafePosition_ = player_.position;
                    hasLastSafePosition_ = true;
                }
                break;
            }

            const Vec3 deltaAfterMove = player_.position - startPos;
            const float movedDistSq = deltaAfterMove.x * deltaAfterMove.x + deltaAfterMove.z * deltaAfterMove.z;
            if (blockedPlanar && movedDistSq < 1e-6f) {
                const Vec3 planarRight{-planarMoveDir.z, 0.0f, planarMoveDir.x};
                const float sideProbe = kPlayerRadius * 0.70f;
                const float fwdProbe = std::max(kBlockSize * 0.45f, std::sqrt(speedSq) * stepDt * 0.9f);
                const float upProbe = kBlockSize * 0.80f;
                const std::array<Vec3, 8> escapeOffsets{
                    planarMoveDir * fwdProbe + planarRight * sideProbe,
                    planarMoveDir * fwdProbe - planarRight * sideProbe,
                    planarRight * sideProbe,
                    planarRight * -sideProbe,
                    planarMoveDir * fwdProbe + Vec3{0.0f, upProbe, 0.0f},
                    planarMoveDir * fwdProbe + planarRight * sideProbe + Vec3{0.0f, upProbe, 0.0f},
                    planarMoveDir * fwdProbe - planarRight * sideProbe + Vec3{0.0f, upProbe, 0.0f},
                    Vec3{0.0f, upProbe, 0.0f},
                };
                for (const Vec3& off : escapeOffsets) {
                    const Vec3 candidate = startPos + off;
                    if (!collidesAt(candidate, playerHeight)) {
                        player_.position = candidate;
                        if (off.y > 0.0f) {
                            verticalVelocity_ = 0.0f;
                            isGrounded_ = true;
                        }
                        break;
                    }
                }
            }

            if (!collidesAt(player_.position, playerHeight)) {
                lastSafePosition_ = player_.position;
                hasLastSafePosition_ = true;
            }
            if (steppedUp) {
                break;
            }
        }
    }

    // Climb assist: snap up to nearby walkable top surfaces under/just ahead of player footprint.
    if (!noclipEnabled_ && speedSq > 0.0001f &&
        verticalVelocity_ <= (kJumpSpeed * 0.30f)) {
        const float invBlockSize = 1.0f / kBlockSize;
        const float sampleRadius = std::max(0.0f, kPlayerRadius - (kBlockSize * 0.25f));
        const float probeForward = kPlayerRadius + kBlockSize * 2.0f;
        const std::array<Vec3, 3> centers{
            Vec3{player_.position.x, player_.position.y, player_.position.z},
            Vec3{player_.position.x + planarMoveDir.x * (probeForward * 0.5f), player_.position.y,
                 player_.position.z + planarMoveDir.z * (probeForward * 0.5f)},
            Vec3{player_.position.x + planarMoveDir.x * probeForward, player_.position.y,
                 player_.position.z + planarMoveDir.z * probeForward},
        };

        const float maxStepUp = kBlockSize * static_cast<float>(kClimbStepVoxels);
        for (const Vec3& center : centers) {
            const std::array<Vec3, 5> samples{
                Vec3{center.x, center.y, center.z},
                Vec3{center.x - sampleRadius, center.y, center.z - sampleRadius},
                Vec3{center.x + sampleRadius, center.y, center.z - sampleRadius},
                Vec3{center.x - sampleRadius, center.y, center.z + sampleRadius},
                Vec3{center.x + sampleRadius, center.y, center.z + sampleRadius},
            };

            float bestFeetY = player_.position.y;
            for (const Vec3& s : samples) {
                const int vx = static_cast<int>(std::floor(s.x * invBlockSize));
                const int vz = static_cast<int>(std::floor(s.z * invBlockSize));
                if (!world_.hasChunkDataAt(vx, vz)) {
                    continue;
                }
                const int top = world_.solidColumnTop(vx, vz);
                if (top < 0) {
                    continue;
                }
                const float feetY = static_cast<float>(top + 1) * kBlockSize;
                if (feetY > bestFeetY) {
                    bestFeetY = feetY;
                }
            }

            if (bestFeetY > player_.position.y && bestFeetY <= player_.position.y + maxStepUp) {
                Vec3 raised = player_.position;
                raised.y = bestFeetY;
                if (!collidesAt(raised, playerHeight)) {
                    player_.position = raised;
                    verticalVelocity_ = 0.0f;
                    isGrounded_ = true;
                    climbCooldownTimer_ = climbCooldownSeconds_;
                    break;
                }
            }
        }
    }

    // Ground adaptation: step down small drops, but fall on bigger ledges.
    if (!noclipEnabled_ && verticalVelocity_ <= 0.0f && (isGrounded_ || hasGroundContact(player_.position))) {
        const float sampleRadius = std::max(kPlayerRadius * 0.9f, kBlockSize * 0.9f);
        float targetGroundY = player_.position.y;
        if (sampleFootprintGroundY(world_, kBlockSize, player_.position.x, player_.position.z, sampleRadius, targetGroundY)) {
            const float drop = player_.position.y - targetGroundY;
            const float maxStepDown = kBlockSize * 1.25f;   // follow small 1-voxel downs
            const float forceFallDrop = kBlockSize * 2.2f;  // larger drops must fall
            if (drop > 0.0005f && drop <= maxStepDown) {
                Vec3 down = player_.position;
                down.y = targetGroundY;
                if (!collidesAt(down, playerHeight)) {
                    player_.position = down;
                    verticalVelocity_ = 0.0f;
                    isGrounded_ = true;
                }
            } else if (drop > forceFallDrop) {
                isGrounded_ = false;
            }
        }
    }
}

void Game::update(float dt) {
    fpsAccum_ += dt;
    ++fpsFrames_;
    if (fpsAccum_ >= 0.25f) {
        displayedFps_ = static_cast<int>(std::round(static_cast<float>(fpsFrames_) / fpsAccum_));
        fpsAccum_ = 0.0f;
        fpsFrames_ = 0;
    }
    updatePerformanceStats(dt);

    if (scene_ != Scene::InGame) {
        return;
    }

    if (dt > 0.0001f && hasLastLocalPosition_) {
        const float dx = player_.position.x - lastLocalPosition_.x;
        const float dz = player_.position.z - lastLocalPosition_.z;
        const float speed = std::sqrt(dx * dx + dz * dz) / dt;
        localFrameMoveSpeed_ = speed;
        localMoveSpeed_ = localMoveSpeed_ * 0.75f + speed * 0.25f;
        if (speed > 0.0001f) {
            Vec3 dir = normalize(Vec3{dx, 0.0f, dz});
            localMoveDir_ = normalize(localMoveDir_ * 0.70f + dir * 0.30f);
        }
    } else if (!hasLastLocalPosition_) {
        hasLastLocalPosition_ = true;
        localFrameMoveSpeed_ = 0.0f;
        localMoveSpeed_ = 0.0f;
    } else {
        localFrameMoveSpeed_ = 0.0f;
    }
    const bool localWalkingNow = localFrameMoveSpeed_ > 0.10f;
    {
        if (localWalkingNow) {
            const Vec3 targetDir = localMoveDir_;
            const float turnBoost = (dot(localFootDir_, targetDir) < 0.0f) ? 2.2f : 1.0f;
            const float alpha = std::clamp(dt * 3.0f * turnBoost, 0.0f, 1.0f);
            localFootDir_ = normalize(localFootDir_ * (1.0f - alpha) + targetDir * alpha);
        }
    }
    {
        const Vec3 faceForward{-std::sin(player_.yaw), 0.0f, -std::cos(player_.yaw)};
        const float startTurnDot = std::cos(kLegTurnStartDegrees * 0.0174532925f);
        const Vec3 currentFacing = normalize(localLegFacingDir_);
        const Vec3 moveDir = normalize(localMoveDir_);
        float facingDot = dot(currentFacing, faceForward);
        const bool movingForward = localWalkingNow && dot(moveDir, faceForward) > 0.55f;
        if (movingForward) {
            const float alpha = std::clamp(dt * (kLegTurnAlignSpeed + 1.8f), 0.0f, 1.0f);
            localLegFacingDir_ = normalize(currentFacing * (1.0f - alpha) + faceForward * alpha);
            facingDot = dot(localLegFacingDir_, faceForward);
        } else if (facingDot < startTurnDot) {
            // Let the face turn first; feet/body only catch up after angle threshold.
            const float alpha = std::clamp(dt * kLegTurnAlignSpeed, 0.0f, 1.0f);
            localLegFacingDir_ = normalize(currentFacing * (1.0f - alpha) + faceForward * alpha);
            facingDot = dot(localLegFacingDir_, faceForward);
        }
        const bool turnInPlace = !localWalkingNow && facingDot < startTurnDot;
        if (turnInPlace) {
            localTurnStepPhase_ += dt * (7.0f + (1.0f - facingDot) * 4.0f);
        } else {
            localTurnStepPhase_ = std::fmod(localTurnStepPhase_, 6.2831853f);
        }
        while (localTurnStepPhase_ > 6.2831853f) {
            localTurnStepPhase_ -= 6.2831853f;
        }
    }

    const float localWalkIntensity = std::clamp(localMoveSpeed_ / std::max(0.001f, kMoveSpeed), 0.0f, 1.0f);
    if (localWalkIntensity > 0.03f) {
        localLegPhase_ += dt * (4.0f + 4.5f * localWalkIntensity);
    }
    while (localLegPhase_ > 6.2831853f) {
        localLegPhase_ -= 6.2831853f;
    }
    {
        const bool groundedWalk = isGrounded_ && !noclipEnabled_ && localWalkIntensity > 0.04f;
        const float targetY = groundedWalk ? std::sin(localLegPhase_ * 2.0f) * (0.010f * localWalkIntensity) : 0.0f;
        const float targetPitch = groundedWalk ? std::sin(localLegPhase_ * 2.0f + 0.8f) * (0.010f * localWalkIntensity) : 0.0f;
        const float targetYaw = groundedWalk ? std::sin(localLegPhase_) * (0.008f * localWalkIntensity) : 0.0f;
        const float smooth = std::clamp(dt * 12.0f, 0.0f, 1.0f);
        walkBobYOffset_ += (targetY - walkBobYOffset_) * smooth;
        walkBobPitchOffset_ += (targetPitch - walkBobPitchOffset_) * smooth;
        walkBobYawOffset_ += (targetYaw - walkBobYawOffset_) * smooth;
    }
    {
        const float breathRate = (isCrouching_ ? 1.05f : 1.0f) * kBreathBaseRateHz * 6.2831853f;
        breathPhase_ += dt * breathRate;
        while (breathPhase_ > 6.2831853f) {
            breathPhase_ -= 6.2831853f;
        }
        const float motionDampen = std::clamp(localWalkIntensity * 1.25f, 0.0f, 0.85f);
        const float amp = (isCrouching_ ? 0.0048f : 0.0038f) * (1.0f - motionDampen);
        const float targetBreathY = std::sin(breathPhase_) * amp;
        const float targetBreathPitch = std::sin(breathPhase_ + 1.2f) * (amp * 1.35f);
        const float targetBodyY = std::sin(breathPhase_) * (amp * 0.75f);
        const float smooth = std::clamp(dt * 7.0f, 0.0f, 1.0f);
        breathYOffset_ += (targetBreathY - breathYOffset_) * smooth;
        breathPitchOffset_ += (targetBreathPitch - breathPitchOffset_) * smooth;
        breathBodyYOffset_ += (targetBodyY - breathBodyYOffset_) * smooth;
    }

    climbCooldownTimer_ = std::max(0.0f, climbCooldownTimer_ - dt);

    const float streamInterval = performanceMode_ ? 0.05f
                                                   : (renderDistanceChunks_ >= 48 ? 0.015f
                                                                                  : (renderDistanceChunks_ >= 24 ? 0.03f : 0.06f));
    streamUpdateAccumulator_ += dt;
    if (streamUpdateAccumulator_ >= streamInterval) {
        world_.updateStreaming(player_.position, kBlockSize, player_.yaw);
        streamUpdateAccumulator_ = std::min(streamUpdateAccumulator_ - streamInterval, streamInterval);
    }
    syncMultiplayer();

    if (remoteVisible_ && hasRemoteTarget_) {
        const float crouchAlpha = std::clamp(dt * 9.0f, 0.0f, 1.0f);
        remoteCrouchAmount_ += (remoteCrouchTarget_ - remoteCrouchAmount_) * crouchAlpha;
        const float alpha = 1.0f - std::exp(-dt * 14.0f);
        remotePlayer_.position += (remoteTargetPosition_ - remotePlayer_.position) * alpha;
        // Grounded remote players should not keep delayed/interpolated vertical offset.
        if (remoteGrounded_) {
            remotePlayer_.position.y = remoteTargetPosition_.y;
        }
        remotePlayer_.yaw += angleDelta(remotePlayer_.yaw, remoteTargetYaw_) * alpha;
        remotePlayer_.pitch += (remoteTargetPitch_ - remotePlayer_.pitch) * alpha;
    }
    const bool remoteAnimFresh = (SDL_GetTicks() - lastRemoteUpdateTicks_) <= 200;
    if (!remoteAnimFresh) {
        remoteFrameMoveSpeed_ = std::max(0.0f, remoteFrameMoveSpeed_ - dt * 2.5f);
        const bool remoteWalkingNow = remoteFrameMoveSpeed_ > 0.10f;
        remoteMoveSpeed_ = std::max(0.0f, remoteMoveSpeed_ - dt * 1.2f);
        {
            if (remoteWalkingNow) {
                const Vec3 targetDir = remoteMoveDir_;
                const float turnBoost = (dot(remoteFootDir_, targetDir) < 0.0f) ? 2.2f : 1.0f;
                const float alpha = std::clamp(dt * 3.0f * turnBoost, 0.0f, 1.0f);
                remoteFootDir_ = normalize(remoteFootDir_ * (1.0f - alpha) + targetDir * alpha);
            }
        }
        {
            const Vec3 faceForward{-std::sin(remotePlayer_.yaw), 0.0f, -std::cos(remotePlayer_.yaw)};
            const float startTurnDot = std::cos(kLegTurnStartDegrees * 0.0174532925f);
            const Vec3 currentFacing = normalize(remoteLegFacingDir_);
            const Vec3 moveDir = normalize(remoteMoveDir_);
            float facingDot = dot(currentFacing, faceForward);
            const bool movingForward = remoteWalkingNow && dot(moveDir, faceForward) > 0.55f;
            if (movingForward) {
                const float alpha = std::clamp(dt * (kLegTurnAlignSpeed + 1.5f), 0.0f, 1.0f);
                remoteLegFacingDir_ = normalize(currentFacing * (1.0f - alpha) + faceForward * alpha);
                facingDot = dot(remoteLegFacingDir_, faceForward);
            } else if (facingDot < startTurnDot) {
                const float alpha = std::clamp(dt * kLegTurnAlignSpeed, 0.0f, 1.0f);
                remoteLegFacingDir_ = normalize(currentFacing * (1.0f - alpha) + faceForward * alpha);
                facingDot = dot(remoteLegFacingDir_, faceForward);
            }
            const bool turnInPlace = !remoteWalkingNow && facingDot < startTurnDot;
            if (turnInPlace) {
                remoteTurnStepPhase_ += dt * (6.5f + (1.0f - facingDot) * 3.5f);
            } else {
                remoteTurnStepPhase_ = std::fmod(remoteTurnStepPhase_, 6.2831853f);
            }
            while (remoteTurnStepPhase_ > 6.2831853f) {
                remoteTurnStepPhase_ -= 6.2831853f;
            }
        }
        const float remoteWalkIntensity = std::clamp(remoteMoveSpeed_ / std::max(0.001f, kMoveSpeed), 0.0f, 1.0f);
        if (remoteWalkIntensity > 0.03f) {
            remoteLegPhase_ += dt * (3.8f + 4.2f * remoteWalkIntensity);
        }
        while (remoteLegPhase_ > 6.2831853f) {
            remoteLegPhase_ -= 6.2831853f;
        }
    }
    {
        const float remoteWalkIntensity = std::clamp(remoteMoveSpeed_ / std::max(0.001f, kMoveSpeed), 0.0f, 1.0f);
        remoteBreathPhase_ += dt * (kBreathBaseRateHz * 6.2831853f);
        while (remoteBreathPhase_ > 6.2831853f) {
            remoteBreathPhase_ -= 6.2831853f;
        }
        const float motionDampen = std::clamp(remoteWalkIntensity * 1.25f, 0.0f, 0.85f);
        const float amp = 0.0036f * (1.0f - motionDampen);
        const float targetBodyY = std::sin(remoteBreathPhase_) * (amp * 0.80f);
        const float smooth = std::clamp(dt * 7.0f, 0.0f, 1.0f);
        remoteBreathBodyYOffset_ += (targetBodyY - remoteBreathBodyYOffset_) * smooth;
    }

    if (noclipEnabled_) {
        verticalVelocity_ = 0.0f;
        isGrounded_ = false;
        lastLocalPosition_ = player_.position;
        hasLastLocalPosition_ = true;
        walkBobYOffset_ = 0.0f;
        walkBobPitchOffset_ = 0.0f;
        walkBobYawOffset_ = 0.0f;
        localFeetRotateWithMove_ = false;
        return;
    }

    verticalVelocity_ = std::max(verticalVelocity_ - (kGravity * dt), -kMaxFallSpeed);

    Vec3 target = player_.position;
    target.y += verticalVelocity_ * dt;
    const float playerHeight = currentPlayerHeight();
    if (!collidesAt(target, playerHeight)) {
        player_.position.y = target.y;
        isGrounded_ = false;
    } else {
        if (verticalVelocity_ < 0.0f) {
            isGrounded_ = true;
        }
        verticalVelocity_ = 0.0f;
    }

    if (hasGroundContact(player_.position)) {
        isGrounded_ = true;
    }

    // Keep capsule feet aligned to terrain when we're effectively grounded.
    if (isGrounded_ && verticalVelocity_ <= 0.0f) {
        const float sampleRadius = std::max(kPlayerRadius * 0.9f, kBlockSize * 0.9f);
        float sampledGroundY = player_.position.y;
        if (sampleFootprintGroundY(world_, kBlockSize, player_.position.x, player_.position.z, sampleRadius, sampledGroundY)) {
            const float dy = player_.position.y - sampledGroundY;
            if (dy > 0.0005f && dy < (kBlockSize * 2.2f)) {
                Vec3 snapped = player_.position;
                snapped.y = sampledGroundY;
                if (!collidesAt(snapped, playerHeight)) {
                    player_.position = snapped;
                    verticalVelocity_ = 0.0f;
                }
            }
        }
    }

    const float minY = kBlockSize * 0.5f;
    const float maxY = std::max(minY, static_cast<float>(world_.height()) * kBlockSize + 4.0f);
    player_.position.y = std::clamp(player_.position.y, minY, maxY);

    if (!collidesAt(player_.position, playerHeight)) {
        stuckFrames_ = 0;
        lastSafePosition_ = player_.position;
        hasLastSafePosition_ = true;
    } else {
        ++stuckFrames_;

        // Resolve overlaps locally first: try a set of small upward/lateral nudges.
        if (stuckFrames_ <= 4) {
            const float n = kBlockSize * 0.7f;
            const std::array<Vec3, 12> offsets{
                Vec3{0.0f, n, 0.0f},
                Vec3{ n, 0.0f, 0.0f},
                Vec3{-n, 0.0f, 0.0f},
                Vec3{0.0f, 0.0f,  n},
                Vec3{0.0f, 0.0f, -n},
                Vec3{ n, n, 0.0f},
                Vec3{-n, n, 0.0f},
                Vec3{0.0f, n,  n},
                Vec3{0.0f, n, -n},
                Vec3{ n, n,  n},
                Vec3{-n, n, -n},
                Vec3{ n, n, -n},
            };
            for (const Vec3& off : offsets) {
                Vec3 candidate = player_.position + off;
                if (!collidesAt(candidate, playerHeight)) {
                    player_.position = candidate;
                    verticalVelocity_ = 0.0f;
                    isGrounded_ = hasGroundContact(player_.position);
                    stuckFrames_ = 0;
                    return;
                }
            }
        }

        if (stuckFrames_ >= 5 && hasLastSafePosition_) {
            player_.position = lastSafePosition_;
            verticalVelocity_ = 0.0f;
            isGrounded_ = true;
        } else if (!hasLastSafePosition_) {
            player_.position = findSpawnPosition();
            lastSafePosition_ = player_.position;
            hasLastSafePosition_ = true;
            verticalVelocity_ = 0.0f;
            isGrounded_ = false;
        }
    }

    lastLocalPosition_ = player_.position;
    hasLastLocalPosition_ = true;

}

void Game::updatePerformanceStats(float dt) {
    perfStatsAccumulator_ += dt;
    if (perfStatsAccumulator_ < 1.0f) {
        return;
    }
    perfStatsAccumulator_ = 0.0f;

    int usedRam = -1;
    int totalRam = -1;
    if (readSystemRamMb(usedRam, totalRam)) {
        ramUsedMb_ = usedRam;
        ramTotalMb_ = totalRam;
    } else {
        ramUsedMb_ = -1;
        ramTotalMb_ = -1;
    }
    gameRamUsedMb_ = readProcessRssMb();
    int systemCpu = -1;
    int gameCpu = -1;
    if (readCpuPercents(systemCpu, gameCpu)) {
        cpuUsagePct_ = systemCpu;
        gameCpuUsagePct_ = gameCpu;
    } else {
        cpuUsagePct_ = -1;
        gameCpuUsagePct_ = -1;
    }
    gpuUsagePct_ = readGpuBusyPercent();
    queryGpuMemoryMb(gpuMemUsedMb_, gpuMemTotalMb_);
}

void Game::render() {
    int w = 1;
    int h = 1;
    SDL_GetWindowSize(window_, &w, &h);

    if (scene_ == Scene::InGame) {
        Player camera = player_;
        const float viewPitch = player_.pitch + walkBobPitchOffset_ + breathPitchOffset_;
        const float viewYaw = player_.yaw + walkBobYawOffset_;
        camera.pitch = viewPitch;
        camera.yaw = viewYaw;
        camera.position.y += currentEyeHeight() + walkBobYOffset_ + breathYOffset_;
        if (!firstPersonView_) {
            const float cosPitch = std::cos(viewPitch);
            const Vec3 forward = {-std::sin(viewYaw) * cosPitch, std::sin(viewPitch), -std::cos(viewYaw) * cosPitch};
            const Vec3 up{0.0f, 1.0f, 0.0f};
            camera.position = camera.position - forward * 1.20f + up * 0.18f;
        }
        renderer_.syncAndRender(world_, camera, w, h);
        renderRemotePlayer(camera, w, h);
        if (firstPersonView_) {
            renderLocalPlayerLegs(w, h);
        } else {
            renderLocalPlayerThirdPerson(camera, w, h);
        }
        renderHud(w, h);
    } else if (scene_ == Scene::MainMenu) {
        glDisable(GL_DEPTH_TEST);
        glClearColor(0.07f, 0.10f, 0.18f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        renderMainMenu(w, h);
        renderHud(w, h);
    } else if (scene_ == Scene::SettingsMenu) {
        glDisable(GL_DEPTH_TEST);
        glClearColor(0.06f, 0.11f, 0.18f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        renderSettingsMenu(w, h);
        renderHud(w, h);
    } else if (scene_ == Scene::HostMenu) {
        glDisable(GL_DEPTH_TEST);
        glClearColor(0.06f, 0.12f, 0.20f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        renderHostMenu(w, h);
        renderHud(w, h);
    } else if (scene_ == Scene::JoinMenu) {
        glDisable(GL_DEPTH_TEST);
        glClearColor(0.06f, 0.12f, 0.20f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        renderJoinMenu(w, h);
        renderHud(w, h);
    } else {
        glDisable(GL_DEPTH_TEST);
        glClearColor(0.06f, 0.12f, 0.20f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        renderPlayMenu(w, h);
        renderHud(w, h);
    }

    SDL_GL_SwapWindow(window_);
}

void Game::startGame(PlayMode mode) {
    mode_ = mode;
    setTextInputActive(false);
    activeInput_ = InputField::None;
    if (mode_ == PlayMode::SinglePlayer) {
        network_.disconnect();
    }
    world_.generateTerrain();

    player_ = Player{};
    player_.position = {0.0f, static_cast<float>(world_.height()) * kBlockSize * 0.65f, 0.0f};
    world_.updateStreaming(player_.position, kBlockSize, player_.yaw);
    player_.position = findSpawnPosition();

    verticalVelocity_ = 0.0f;
    isGrounded_ = false;
    isCrouching_ = false;
    remoteVisible_ = false;
    remoteGrounded_ = false;
    remoteAuthoritativeFeetY_ = 0.0f;
    lastRemoteUpdateTicks_ = 0;
    hasRemoteTarget_ = false;
    hasLastRemotePosition_ = false;
    remoteMoveSpeed_ = 0.0f;
    remoteFrameMoveSpeed_ = 0.0f;
    remoteMoveDir_ = {0.0f, 0.0f, -1.0f};
    remoteFootDir_ = {0.0f, 0.0f, -1.0f};
    remoteLegFacingDir_ = {0.0f, 0.0f, -1.0f};
    remoteLegPhase_ = 0.0f;
    remoteTurnStepPhase_ = 0.0f;
    hasLastLocalPosition_ = false;
    localMoveSpeed_ = 0.0f;
    localFrameMoveSpeed_ = 0.0f;
    localMoveDir_ = {0.0f, 0.0f, -1.0f};
    localFootDir_ = {0.0f, 0.0f, -1.0f};
    localLegFacingDir_ = {0.0f, 0.0f, -1.0f};
    localLegPhase_ = 0.0f;
    localTurnStepPhase_ = 0.0f;
    breathPhase_ = 0.0f;
    breathYOffset_ = 0.0f;
    breathPitchOffset_ = 0.0f;
    breathBodyYOffset_ = 0.0f;
    remoteBreathPhase_ = 1.3f;
    remoteBreathBodyYOffset_ = 0.0f;
    localFeetRotateWithMove_ = false;
    firstPersonView_ = true;
    streamUpdateAccumulator_ = 0.08f;
    stuckFrames_ = 0;
    lastSafePosition_ = player_.position;
    hasLastSafePosition_ = true;
    noclipEnabled_ = false;
    climbCooldownTimer_ = 0.0f;

    scene_ = Scene::InGame;
    setMouseCaptured(true);
}

void Game::applyRenderDistanceSetting() {
    // Respect requested distance more directly; only force low-spec when user enables it.
    const bool autoLowSpec = performanceMode_;
    const int streamRadius = std::clamp(renderDistanceChunks_, 2, 64);
    world_.setLoadRadiusChunks(streamRadius);
    const int streamBuildBudget = autoLowSpec ? std::clamp(2 + (streamRadius / 8), 2, 14)
                                              : std::clamp(4 + (streamRadius / 6), 4, 22);
    const int streamUnloadBudget = autoLowSpec ? std::clamp(10 + streamRadius, 12, 96)
                                               : std::clamp(16 + streamRadius * 2, 24, 180);
    const int streamTimeBudgetMs = autoLowSpec ? 2 : 4;
    world_.setStreamingTuning(streamBuildBudget, streamUnloadBudget, streamTimeBudgetMs);

    const int meshBuildBudget = autoLowSpec ? std::clamp(2 + (streamRadius / 10), 2, 10)
                                            : std::clamp(4 + (streamRadius / 8), 4, 14);
    const int meshRebuildBudget = autoLowSpec ? std::clamp(2 + (streamRadius / 12), 2, 8)
                                              : std::clamp(3 + (streamRadius / 10), 3, 12);
    const int meshTimeBudgetMs = autoLowSpec ? 2 : 4;
    renderer_.setMeshBudgets(meshBuildBudget, meshRebuildBudget, meshTimeBudgetMs);

    const float distanceScale = autoLowSpec ? 3.0f : 4.8f;
    const float distance = static_cast<float>(world_.chunkSize() * renderDistanceChunks_) * kBlockSize * distanceScale;
    renderer_.setRenderDistance(distance);
    renderer_.setGpuChunkRendering(true);
    renderer_.setLowSpecMode(autoLowSpec);
}

void Game::setMouseCaptured(bool captured) {
    SDL_SetRelativeMouseMode(captured ? SDL_TRUE : SDL_FALSE);
    SDL_ShowCursor(captured ? SDL_DISABLE : SDL_ENABLE);
}

void Game::applyVsyncSetting() {
    if (!glContext_) {
        return;
    }
    const int interval = vsyncEnabled_ ? 1 : 0;
    if (SDL_GL_SetSwapInterval(interval) != 0) {
        SDL_Log("SDL_GL_SetSwapInterval failed: %s", SDL_GetError());
    }
}

int Game::currentFpsLimit() const {
    switch (fpsLimitMode_) {
        case 1: return 60;
        case 2: return 120;
        case 3: return 240;
        default: return 0;
    }
}

void Game::setTextInputActive(bool active) {
    if (active) {
        SDL_StartTextInput();
    } else {
        SDL_StopTextInput();
    }
}

uint16_t Game::parsePortOrDefault(const std::string& text, uint16_t fallback) const {
    if (text.empty()) {
        return fallback;
    }
    int value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') {
            return fallback;
        }
        value = value * 10 + (c - '0');
        if (value > 65535) {
            return fallback;
        }
    }
    if (value <= 0) {
        return fallback;
    }
    return static_cast<uint16_t>(value);
}

void Game::renderMainMenu(int w, int h) {
    Button play{w * 0.5f - 120.0f, h * 0.5f - 30.0f, 240.0f, 46.0f, "PLAY"};
    Button quit{w * 0.5f - 120.0f, h * 0.5f + 28.0f, 240.0f, 46.0f, "QUIT"};
    Button settings{w * 0.5f - 120.0f, h * 0.5f + 86.0f, 240.0f, 46.0f, "SETTINGS"};
    const float playerBoxX = 24.0f;
    const float playerBoxY = std::max(24.0f, static_cast<float>(h) - 72.0f);
    Button playerNameBox{playerBoxX, playerBoxY, 260.0f, 40.0f, ""};

    begin2D(w, h);
    drawText2D(w * 0.5f - 80.0f, h * 0.28f, "HYXEL", 5.0f, 0.92f, 0.95f, 1.0f);
    const bool nameHover = activeInput_ == InputField::PlayerName || isButtonHovered(playerNameBox);
    glColor3f(nameHover ? 0.20f : 0.14f, nameHover ? 0.28f : 0.20f, nameHover ? 0.40f : 0.32f);
    glBegin(GL_QUADS);
    glVertex2f(playerNameBox.x, playerNameBox.y);
    glVertex2f(playerNameBox.x + playerNameBox.w, playerNameBox.y);
    glVertex2f(playerNameBox.x + playerNameBox.w, playerNameBox.y + playerNameBox.h);
    glVertex2f(playerNameBox.x, playerNameBox.y + playerNameBox.h);
    glEnd();
    glColor3f(nameHover ? 0.86f : 0.70f, nameHover ? 0.92f : 0.78f, nameHover ? 0.98f : 0.88f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(playerNameBox.x, playerNameBox.y);
    glVertex2f(playerNameBox.x + playerNameBox.w, playerNameBox.y);
    glVertex2f(playerNameBox.x + playerNameBox.w, playerNameBox.y + playerNameBox.h);
    glVertex2f(playerNameBox.x, playerNameBox.y + playerNameBox.h);
    glEnd();
    const float nameLabelY = std::max(6.0f, playerNameBox.y - 18.0f);
    drawText2D(playerNameBox.x, nameLabelY, "PLAYER NAME", 1.4f, 0.86f, 0.90f, 0.96f);
    const char* displayName = playerName_.empty() ? "PLAYER" : playerName_.c_str();
    const float nameScale = 1.8f;
    const float nameX = playerNameBox.x + 10.0f;
    const float nameY = playerNameBox.y + 10.0f;
    drawText2D(nameX, nameY, displayName, nameScale, 0.95f, 0.97f, 1.0f);
    if (activeInput_ == InputField::PlayerName) {
        const int len = static_cast<int>(std::strlen(displayName));
        const float textWidth = (static_cast<float>(len) * 6.0f - 1.0f) * nameScale;
        const float caretX = nameX + std::max(0.0f, textWidth) + 2.0f;
        if ((SDL_GetTicks() / 450) % 2 == 0) {
            glColor3f(0.95f, 0.97f, 1.0f);
            glBegin(GL_QUADS);
            glVertex2f(caretX, nameY);
            glVertex2f(caretX + 2.0f, nameY);
            glVertex2f(caretX + 2.0f, nameY + 12.0f);
            glVertex2f(caretX, nameY + 12.0f);
            glEnd();
        }
    }
    renderButton(play, isButtonHovered(play));
    renderButton(quit, isButtonHovered(quit));
    renderButton(settings, isButtonHovered(settings));
    end2D();
}

void Game::renderPlayMenu(int w, int h) {
    Button single{w * 0.5f - 140.0f, h * 0.5f - 62.0f, 280.0f, 42.0f, "SINGLE PLAYER"};
    Button quick{w * 0.5f - 140.0f, h * 0.5f - 10.0f, 280.0f, 42.0f, "QUICK LOCAL TEST"};
    Button host{w * 0.5f - 140.0f, h * 0.5f + 42.0f, 280.0f, 42.0f, "HOST"};
    Button join{w * 0.5f - 140.0f, h * 0.5f + 94.0f, 280.0f, 42.0f, "JOIN"};
    Button back{w * 0.5f - 140.0f, h * 0.5f + 146.0f, 280.0f, 42.0f, "BACK"};

    begin2D(w, h);
    drawText2D(w * 0.5f - 140.0f, h * 0.24f, "PLAY MODE", 3.0f, 0.92f, 0.95f, 1.0f);
    renderButton(single, isButtonHovered(single));
    renderButton(quick, isButtonHovered(quick));
    renderButton(host, isButtonHovered(host));
    renderButton(join, isButtonHovered(join));
    renderButton(back, isButtonHovered(back));
    end2D();
}

void Game::renderSettingsMenu(int w, int h) {
    Button perf{w * 0.5f - 140.0f, h * 0.5f + 62.0f, 280.0f, 42.0f, ""};
    Button vsync{w * 0.5f - 140.0f, h * 0.5f + 104.0f, 280.0f, 42.0f, ""};
    Button fpsLimit{w * 0.5f - 140.0f, h * 0.5f + 146.0f, 280.0f, 42.0f, ""};
    Button back{w * 0.5f - 140.0f, h * 0.5f + 188.0f, 280.0f, 42.0f, "BACK"};

    char rdText[64];
    std::snprintf(rdText, sizeof(rdText), "RENDER DISTANCE: %d", renderDistanceChunks_);
    const float sliderX = w * 0.5f - 140.0f;
    const float sliderY = h * 0.5f - 2.0f;
    const float sliderW = 280.0f;
    const float sliderH = 12.0f;
    const float t = static_cast<float>(renderDistanceChunks_ - 1) / 63.0f;
    const float knobX = sliderX + t * sliderW;
    const Button knob{knobX - 9.0f, sliderY - 6.0f, 18.0f, 24.0f, ""};

    begin2D(w, h);
    drawText2D(w * 0.5f - 160.0f, h * 0.28f, "SETTINGS", 4.0f, 0.92f, 0.95f, 1.0f);
    drawText2D(w * 0.5f - 150.0f, h * 0.5f - 62.0f, rdText, 2.1f, 0.90f, 0.94f, 1.0f);

    glColor3f(0.14f, 0.22f, 0.34f);
    glBegin(GL_QUADS);
    glVertex2f(sliderX, sliderY);
    glVertex2f(sliderX + sliderW, sliderY);
    glVertex2f(sliderX + sliderW, sliderY + sliderH);
    glVertex2f(sliderX, sliderY + sliderH);
    glEnd();
    glColor3f(0.24f, 0.36f, 0.55f);
    glBegin(GL_QUADS);
    glVertex2f(sliderX, sliderY);
    glVertex2f(knobX, sliderY);
    glVertex2f(knobX, sliderY + sliderH);
    glVertex2f(sliderX, sliderY + sliderH);
    glEnd();
    const bool knobHover = draggingRenderDistanceSlider_ || isButtonHovered(knob);
    glColor3f(knobHover ? 0.92f : 0.80f, knobHover ? 0.96f : 0.88f, 1.00f);
    glBegin(GL_QUADS);
    glVertex2f(knob.x, knob.y);
    glVertex2f(knob.x + knob.w, knob.y);
    glVertex2f(knob.x + knob.w, knob.y + knob.h);
    glVertex2f(knob.x, knob.y + knob.h);
    glEnd();

    const bool perfHover = isButtonHovered(perf);
    const float pR = perfHover ? 0.24f : 0.17f;
    const float pG = perfHover ? 0.33f : 0.24f;
    const float pB = perfHover ? 0.48f : 0.34f;
    glColor3f(pR, pG, pB);
    glBegin(GL_QUADS);
    glVertex2f(perf.x, perf.y);
    glVertex2f(perf.x + perf.w, perf.y);
    glVertex2f(perf.x + perf.w, perf.y + perf.h);
    glVertex2f(perf.x, perf.y + perf.h);
    glEnd();
    glColor3f(0.64f, 0.74f, 0.90f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(perf.x, perf.y);
    glVertex2f(perf.x + perf.w, perf.y);
    glVertex2f(perf.x + perf.w, perf.y + perf.h);
    glVertex2f(perf.x, perf.y + perf.h);
    glEnd();

    drawText2D(perf.x + 10.0f, perf.y + 12.0f, "PERFORMANCE MODE", 1.8f, 0.93f, 0.96f, 1.0f);
    const float pillW = 74.0f;
    const float pillH = 24.0f;
    const float pillX = perf.x + perf.w - pillW - 10.0f;
    const float pillY = perf.y + (perf.h - pillH) * 0.5f;
    glColor3f(performanceMode_ ? 0.24f : 0.30f, performanceMode_ ? 0.60f : 0.34f, performanceMode_ ? 0.30f : 0.38f);
    glBegin(GL_QUADS);
    glVertex2f(pillX, pillY);
    glVertex2f(pillX + pillW, pillY);
    glVertex2f(pillX + pillW, pillY + pillH);
    glVertex2f(pillX, pillY + pillH);
    glEnd();
    const float dotW = 30.0f;
    const float dotX = performanceMode_ ? (pillX + pillW - dotW - 3.0f) : (pillX + 3.0f);
    glColor3f(0.95f, 0.97f, 1.0f);
    glBegin(GL_QUADS);
    glVertex2f(dotX, pillY + 3.0f);
    glVertex2f(dotX + dotW, pillY + 3.0f);
    glVertex2f(dotX + dotW, pillY + pillH - 3.0f);
    glVertex2f(dotX, pillY + pillH - 3.0f);
    glEnd();

    const bool vsyncHover = isButtonHovered(vsync);
    renderButton(vsync, vsyncHover);
    drawText2D(vsync.x + 12.0f, vsync.y + 12.0f, vsyncEnabled_ ? "VSYNC: ON" : "VSYNC: OFF", 1.8f, 0.95f, 0.97f, 1.0f);

    renderButton(fpsLimit, isButtonHovered(fpsLimit));
    const int limit = currentFpsLimit();
    char fpsLimitText[48];
    if (limit > 0) {
        std::snprintf(fpsLimitText, sizeof(fpsLimitText), "FPS LIMIT: %d", limit);
    } else {
        std::snprintf(fpsLimitText, sizeof(fpsLimitText), "FPS LIMIT: OFF");
    }
    drawText2D(fpsLimit.x + 12.0f, fpsLimit.y + 12.0f, fpsLimitText, 1.8f, 0.95f, 0.97f, 1.0f);

    renderButton(back, isButtonHovered(back));
    end2D();
}

void Game::renderHostMenu(int w, int h) {
    Button portBox{w * 0.5f - 140.0f, h * 0.5f - 26.0f, 280.0f, 42.0f, ""};
    Button start{w * 0.5f - 140.0f, h * 0.5f + 28.0f, 280.0f, 42.0f, "START HOST"};
    Button back{w * 0.5f - 140.0f, h * 0.5f + 80.0f, 280.0f, 42.0f, "BACK"};

    begin2D(w, h);
    drawText2D(w * 0.5f - 80.0f, h * 0.28f, "HOST", 4.0f, 0.92f, 0.95f, 1.0f);
    drawText2D(w * 0.5f - 140.0f, h * 0.5f - 54.0f, "PORT", 2.2f, 0.90f, 0.94f, 1.0f);
    renderButton(portBox, activeInput_ == InputField::HostPort || isButtonHovered(portBox));
    drawText2D(portBox.x + 10.0f, portBox.y + 11.0f, hostPortInput_.c_str(), 2.0f, 0.96f, 0.98f, 1.0f);
    renderButton(start, isButtonHovered(start));
    renderButton(back, isButtonHovered(back));
    drawText2D(w * 0.5f - 140.0f, h * 0.5f + 136.0f, hostStatus_.c_str(), 2.0f, 0.90f, 0.94f, 1.0f);
    end2D();
}

void Game::renderJoinMenu(int w, int h) {
    Button ipBox{w * 0.5f - 140.0f, h * 0.5f - 60.0f, 280.0f, 42.0f, ""};
    Button portBox{w * 0.5f - 140.0f, h * 0.5f - 8.0f, 280.0f, 42.0f, ""};
    Button connect{w * 0.5f - 140.0f, h * 0.5f + 44.0f, 280.0f, 42.0f, "CONNECT"};
    Button back{w * 0.5f - 140.0f, h * 0.5f + 96.0f, 280.0f, 42.0f, "BACK"};

    begin2D(w, h);
    drawText2D(w * 0.5f - 80.0f, h * 0.24f, "JOIN", 4.0f, 0.92f, 0.95f, 1.0f);
    drawText2D(w * 0.5f - 140.0f, h * 0.5f - 88.0f, "IP", 2.2f, 0.90f, 0.94f, 1.0f);
    renderButton(ipBox, activeInput_ == InputField::JoinIp || isButtonHovered(ipBox));
    drawText2D(ipBox.x + 10.0f, ipBox.y + 11.0f, joinIpInput_.c_str(), 2.0f, 0.96f, 0.98f, 1.0f);
    drawText2D(w * 0.5f - 140.0f, h * 0.5f - 36.0f, "PORT", 2.2f, 0.90f, 0.94f, 1.0f);
    renderButton(portBox, activeInput_ == InputField::JoinPort || isButtonHovered(portBox));
    drawText2D(portBox.x + 10.0f, portBox.y + 11.0f, joinPortInput_.c_str(), 2.0f, 0.96f, 0.98f, 1.0f);
    renderButton(connect, isButtonHovered(connect));
    renderButton(back, isButtonHovered(back));
    drawText2D(w * 0.5f - 140.0f, h * 0.5f + 150.0f, joinStatus_.c_str(), 2.0f, 0.90f, 0.94f, 1.0f);
    end2D();
}

void Game::renderHud(int w, int h) {
    char fpsText[32];
    std::snprintf(fpsText, sizeof(fpsText), "FPS: %d", displayedFps_);
    char ramText[96];
    char cpuUseText[32];
    char gpuUseText[96];
    if (ramUsedMb_ >= 0 && ramTotalMb_ > 0) {
        const int ramPct = std::clamp(
            static_cast<int>(std::round((static_cast<float>(ramUsedMb_) / static_cast<float>(ramTotalMb_)) * 100.0f)),
            0, 100);
        const double ramUsedGb = static_cast<double>(ramUsedMb_) / 1024.0;
        std::snprintf(ramText, sizeof(ramText), "RAM: %d%% (%.1f GB)", ramPct, ramUsedGb);
    } else {
        std::snprintf(ramText, sizeof(ramText), "RAM: N/A");
    }
    if (cpuUsagePct_ >= 0) {
        std::snprintf(cpuUseText, sizeof(cpuUseText), "CPU: %d%%", cpuUsagePct_);
    } else {
        std::snprintf(cpuUseText, sizeof(cpuUseText), "CPU: N/A");
    }
    if (gpuUsagePct_ > 0) {
        if (gpuMemTotalMb_ > 0 && gpuMemUsedMb_ >= 0) {
            const double gpuUsedGb = static_cast<double>(gpuMemUsedMb_) / 1024.0;
            std::snprintf(gpuUseText, sizeof(gpuUseText), "GPU: %d%% (%.1f GB)", gpuUsagePct_, gpuUsedGb);
        } else {
            std::snprintf(gpuUseText, sizeof(gpuUseText), "GPU: %d%%", gpuUsagePct_);
        }
    } else {
        if (gpuMemTotalMb_ > 0 && gpuMemUsedMb_ >= 0) {
            const int memPct = std::clamp(
                static_cast<int>(std::round((static_cast<float>(gpuMemUsedMb_) / static_cast<float>(gpuMemTotalMb_)) * 100.0f)),
                0, 100);
            const double gpuUsedGb = static_cast<double>(gpuMemUsedMb_) / 1024.0;
            std::snprintf(gpuUseText, sizeof(gpuUseText), "GPU: %d%%* (%.1f GB)", memPct, gpuUsedGb);
        } else if (gpuUsageEstimatePct_ >= 0) {
            std::snprintf(gpuUseText, sizeof(gpuUseText), "GPU: ~%d%%", gpuUsageEstimatePct_);
        } else {
            std::snprintf(gpuUseText, sizeof(gpuUseText), "GPU: 0%%");
        }
    }

    const float hudScale = 1.6f;
    const float panelPad = 8.0f;
    const float lineH = 18.0f;
    const float panelW = 320.0f;
    const float panelH = 4.0f * lineH + panelPad * 2.0f;
    const float panelX = static_cast<float>(w) - panelW - 10.0f;
    const float panelY = 8.0f;
    const float textX = panelX + panelPad;
    const float textY = panelY + panelPad;

    begin2D(w, h);
    glColor3f(0.06f, 0.10f, 0.16f);
    glBegin(GL_QUADS);
    glVertex2f(panelX, panelY);
    glVertex2f(panelX + panelW, panelY);
    glVertex2f(panelX + panelW, panelY + panelH);
    glVertex2f(panelX, panelY + panelH);
    glEnd();
    glColor3f(0.42f, 0.52f, 0.66f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(panelX, panelY);
    glVertex2f(panelX + panelW, panelY);
    glVertex2f(panelX + panelW, panelY + panelH);
    glVertex2f(panelX, panelY + panelH);
    glEnd();

    drawText2D(textX, textY + 0.0f * lineH, fpsText, hudScale, 0.94f, 0.96f, 1.0f);
    drawText2D(textX, textY + 1.0f * lineH, ramText, hudScale, 0.90f, 0.95f, 1.0f);
    drawText2D(textX, textY + 2.0f * lineH, cpuUseText, hudScale, 0.90f, 0.95f, 1.0f);
    drawText2D(textX, textY + 3.0f * lineH, gpuUseText, hudScale, 0.90f, 0.95f, 1.0f);
    if (scene_ == Scene::InGame) {
        drawText2D(12.0f, 10.0f, modeLabel(), 2.0f, 0.88f, 0.92f, 0.98f);
        if (noclipEnabled_) {
            drawText2D(12.0f, 32.0f, "NOCLIP [N]", 2.0f, 0.90f, 0.98f, 0.90f);
        }
    }
    end2D();
}

void Game::renderLocalPlayerLegs(int w, int h) const {
    const float fovY = 1.0f;
    const float aspect = static_cast<float>(w) / static_cast<float>(h);
    const float nearPlane = 0.05f;
    const float farPlane = 220.0f;
    const float f = 1.0f / std::tan(fovY * 0.5f);
    const float m00 = f / aspect;
    const float m11 = f;
    const float m22 = (farPlane + nearPlane) / (nearPlane - farPlane);
    const float m23 = (2.0f * farPlane * nearPlane) / (nearPlane - farPlane);

    GLfloat proj[16] = {
        m00, 0.0f, 0.0f, 0.0f,
        0.0f, m11, 0.0f, 0.0f,
        0.0f, 0.0f, m22, -1.0f,
        0.0f, 0.0f, m23, 0.0f,
    };

    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(proj);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glRotatef(-(player_.pitch + walkBobPitchOffset_ + breathPitchOffset_) * 57.2958f, 1.0f, 0.0f, 0.0f);
    glRotatef(-(player_.yaw + walkBobYawOffset_) * 57.2958f, 0.0f, 1.0f, 0.0f);
    glTranslatef(-player_.position.x, -(player_.position.y + currentEyeHeight() + walkBobYOffset_ + breathYOffset_),
                 -player_.position.z);

    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);

    const Vec3 up{0.0f, 1.0f, 0.0f};
    const Vec3 faceForward{-std::sin(player_.yaw), 0.0f, -std::cos(player_.yaw)};
    Vec3 bodyForward = normalize(localLegFacingDir_);
    if (length(bodyForward) < 1e-4f) {
        bodyForward = faceForward;
    }
    const Vec3 bodyRight = normalize(cross(bodyForward, up));
    const float crouchDrop = kCrouchAnimDrop * crouchAmount_;
    const Vec3 pelvis{player_.position.x, player_.position.y + 0.63f + breathBodyYOffset_ - crouchDrop, player_.position.z};

    const float walkIntensity = std::clamp(localMoveSpeed_ / std::max(0.001f, kMoveSpeed), 0.0f, 1.0f);
    const Vec3 gaitDir = normalize(localFootDir_); // step travel direction
    const Vec3 stepTravelDir = gaitDir;
    Vec3 footFacingDir = normalize(localLegFacingDir_);
    if (length(footFacingDir) < 1e-4f) {
        footFacingDir = bodyForward;
    }
    Vec3 footRightBasis = normalize(cross(footFacingDir, up));
    if (length(footRightBasis) < 1e-4f) {
        footRightBasis = bodyRight;
    }
    const Vec3 hipRight = bodyRight;
    const float phase = localLegPhase_;
    const float stride = 0.165f * walkIntensity;
    const float liftAmp = 0.030f * walkIntensity;
    const float facingDot = std::clamp(dot(footFacingDir, faceForward), -1.0f, 1.0f);
    const float turnStrength = std::clamp((1.0f - facingDot) / 0.55f, 0.0f, 1.0f);
    const float startTurnDot = std::cos(kLegTurnStartDegrees * 0.0174532925f);
    const float turnInPlaceBlend = std::clamp((0.10f - localFrameMoveSpeed_) / 0.10f, 0.0f, 1.0f);
    const float turnOver = std::clamp((startTurnDot - facingDot) / (startTurnDot - 0.25f), 0.0f, 1.0f);
    const float turnInPlaceStrength = std::max(turnStrength, turnOver) * turnInPlaceBlend;
    const float turnDir = (cross(footFacingDir, faceForward).y >= 0.0f) ? 1.0f : -1.0f;
    const Vec3 torsoForward = bodyForward;
    const Vec3 torsoRight = bodyRight;
    const float hipOffset = 0.045f;
    const float thighLen = 0.31f * (1.0f - 0.18f * crouchAmount_);
    const float shinLen = 0.31f * (1.0f - 0.18f * crouchAmount_);
    const float footLen = 0.11f;
    const float footH = 0.035f;
    const float baseFootForward = 0.010f;
    const float footHalfW = 0.022f;

    const float leftSwing = std::sin(phase + 0.0f);
    const float rightSwing = std::sin(phase + 3.1415926f);
    const Vec3 leftFootXZ = (pelvis + hipRight * (-hipOffset)) + stepTravelDir * (baseFootForward + leftSwing * stride);
    const Vec3 rightFootXZ = (pelvis + hipRight * (hipOffset)) + stepTravelDir * (baseFootForward + rightSwing * stride);
    const float leftGround = sampleSurfaceY(world_, kBlockSize, leftFootXZ.x, leftFootXZ.z, player_.position.y);
    const float rightGround = sampleSurfaceY(world_, kBlockSize, rightFootXZ.x, rightFootXZ.z, player_.position.y);
    const float groundDelta = std::clamp(rightGround - leftGround, -0.12f, 0.12f);
    const float avgGround = 0.5f * (leftGround + rightGround);
    const float pelvisBaseY = player_.position.y + 0.63f + breathBodyYOffset_ - crouchDrop;
    const float pelvisY = std::max(pelvisBaseY - 0.03f, avgGround + (thighLen + shinLen) - 0.02f);
    const Vec3 pelvisSynced{pelvis.x, pelvisY, pelvis.z};

    auto drawLeg = [&](float sideSign, float phaseOffset) {
        const float sideHipLift = std::clamp(sideSign * groundDelta * 0.28f, -0.05f, 0.05f);
        const Vec3 hip = pelvisSynced + hipRight * (hipOffset * sideSign) + up * sideHipLift;
        const float cycle = std::fmod((phase + phaseOffset) / (2.0f * 3.1415926f), 1.0f);
        const float normCycle = (cycle < 0.0f) ? (cycle + 1.0f) : cycle;
        const float stanceRatio = 0.66f;
        const float liftScale = isGrounded_ ? std::clamp((walkIntensity - 0.06f) / 0.94f, 0.0f, 1.0f) : 1.0f;
        float footForwardOffset = 0.0f;
        float lift = 0.0f;
        if (normCycle < stanceRatio) {
            const float t = normCycle / stanceRatio;
            footForwardOffset = (0.62f - 1.24f * t) * stride;
            lift = 0.0f;
        } else {
            const float t = (normCycle - stanceRatio) / (1.0f - stanceRatio);
            footForwardOffset = (-0.62f + 1.24f * t) * stride;
            lift = std::sin(t * 3.1415926f) * (liftAmp * 0.85f) * liftScale;
        }
        // While turning, add a small pivot-lift so the turn feels stepped, not sliding.
        const float turnLiftPhase = std::sin(localTurnStepPhase_ + phaseOffset);
        const float turnLift = std::max(0.0f, turnLiftPhase) * (0.032f * turnInPlaceStrength);
        lift += turnLift;
        const Vec3 turnSideOffset = hipRight * (turnDir * 0.030f * turnInPlaceStrength);
        const Vec3 footXZ = hip + turnSideOffset + stepTravelDir * (baseFootForward + footForwardOffset);
        const float fallbackY = player_.position.y;
        const float groundCenter = sampleSurfaceY(world_, kBlockSize, footXZ.x, footXZ.z, fallbackY);
        const float groundFront = sampleSurfaceY(world_, kBlockSize, footXZ.x + footFacingDir.x * (footLen * 0.5f),
                                                 footXZ.z + footFacingDir.z * (footLen * 0.5f), groundCenter);
        const float groundBack = sampleSurfaceY(world_, kBlockSize, footXZ.x - footFacingDir.x * (footLen * 0.5f),
                                                footXZ.z - footFacingDir.z * (footLen * 0.5f), groundCenter);
        const float groundRight = sampleSurfaceY(world_, kBlockSize, footXZ.x + footRightBasis.x * footHalfW,
                                                 footXZ.z + footRightBasis.z * footHalfW, groundCenter);
        const float groundLeft = sampleSurfaceY(world_, kBlockSize, footXZ.x - footRightBasis.x * footHalfW,
                                                footXZ.z - footRightBasis.z * footHalfW, groundCenter);
        const float groundRef = isGrounded_ ? groundCenter : (hip.y - (thighLen + shinLen) + 0.02f);
        float footY = groundRef + lift;
        footY = std::clamp(footY, hip.y - (thighLen + shinLen) + 0.005f, hip.y - 0.04f);
        const Vec3 footSole{footXZ.x, footY, footXZ.z};

        Vec3 kneeBendDir = footFacingDir;
        kneeBendDir = normalize(kneeBendDir + hipRight * (sideSign * 0.22f));
        if (length(kneeBendDir) < 1e-4f) {
            kneeBendDir = footFacingDir;
        }
        const float dx = dot(footSole - hip, kneeBendDir);
        const float dy = footSole.y - hip.y;
        float dist = std::sqrt(dx * dx + dy * dy);
        const float maxReach = thighLen + shinLen - 0.001f;
        dist = std::clamp(dist, 0.04f, maxReach);
        // Keep knees a bit straighter by biasing leg extension toward max reach.
        dist = std::clamp(dist * 0.72f + maxReach * 0.28f, 0.04f, maxReach);
        const float cosA = std::clamp((thighLen * thighLen + dist * dist - shinLen * shinLen) / (2.0f * thighLen * dist),
                                      -1.0f, 1.0f);
        const float baseAng = std::atan2(dy, dx);
        const float kneeAng = baseAng + std::acos(cosA);
        const Vec3 knee = hip + kneeBendDir * (std::cos(kneeAng) * thighLen) + up * (std::sin(kneeAng) * thighLen);

        glColor3f(0.34f, 0.30f, 0.24f);
        drawSegmentBox(hip, knee, hipRight, 0.028f, 0.028f); // thigh
        const float footPitch = std::clamp(std::atan2(groundFront - groundBack, footLen), -0.70f, 0.70f);
        const float footRoll = std::clamp(std::atan2(groundRight - groundLeft, footHalfW * 2.0f), -0.60f, 0.60f);
        Vec3 footForward = normalize(footFacingDir + up * std::tan(footPitch));
        if (length(footForward) < 1e-4f) {
            footForward = footFacingDir;
        }
        Vec3 footRight = normalize(cross(footForward, up));
        if (length(footRight) < 1e-4f) {
            footRight = footRightBasis;
        }
        Vec3 footUp = normalize(cross(footRight, footForward) + footRight * std::tan(footRoll));
        footRight = normalize(cross(footForward, footUp));
        const Vec3 ankle = footSole + footUp * footH;
        glColor3f(0.28f, 0.25f, 0.20f);
        drawSegmentBox(knee, ankle, hipRight, 0.024f, 0.024f); // leg
        glColor3f(0.22f, 0.22f, 0.24f);
        const Vec3 footCenter = footSole + footUp * (footH * 0.5f) + footForward * (footLen * 0.12f);
        drawOrientedBox(footCenter, footRight, footUp, footForward, 0.030f, footH * 0.5f, footLen * 0.5f); // foot
    };

    drawLeg(-1.0f, 0.0f);
    drawLeg(1.0f, 3.1415926f);

    // First-person self render: draw the whole body except the head.
    const float torsoY = player_.position.y + 0.74f + breathBodyYOffset_ - crouchDrop * 1.05f;
    const float torsoHalfHeight = 0.16f;
    const float torsoHalfW = 0.072f;
    const float torsoHalfD = 0.046f;
    const float bend = std::clamp(crouchAmount_, 0.0f, 1.0f) * 0.35f;

    glColor3f(0.82f, 0.24f, 0.24f);
    const Vec3 lowerCenter{player_.position.x, torsoY - torsoHalfHeight * 0.35f, player_.position.z};
    drawOrientedBox(lowerCenter, torsoRight, up, torsoForward, torsoHalfW, torsoHalfHeight * 0.65f, torsoHalfD);

    const Vec3 upperPivot{player_.position.x, torsoY + torsoHalfHeight * 0.10f, player_.position.z};
    const Vec3 bendForward = normalize(torsoForward * std::cos(bend) + up * -std::sin(bend));
    const Vec3 bendUp = normalize(cross(torsoRight, bendForward));
    const Vec3 upperCenter = upperPivot + bendUp * (torsoHalfHeight * 0.45f);
    drawOrientedBox(upperCenter, torsoRight, bendUp, bendForward, torsoHalfW, torsoHalfHeight * 0.55f, torsoHalfD);

    glColor3f(0.90f, 0.78f, 0.66f);
    const Vec3 neckBase = upperCenter + bendUp * (torsoHalfHeight * 0.55f);
    const Vec3 neckTop = neckBase + bendUp * 0.065f;
    drawSegmentBox(neckBase, neckTop, torsoRight, 0.018f, 0.018f);
    auto drawArmAndFist = [&](float sideSign, float armSwingPhase, float rCol, float gCol, float bCol) {
        const float armBreath = std::sin(breathPhase_ + armSwingPhase) * 0.003f;
        const float armBreathForward = std::sin(breathPhase_ + armSwingPhase + 0.8f) * 0.002f;
        const float handSwing = std::sin(phase + armSwingPhase) * (0.040f * walkIntensity);
        const Vec3 shoulder =
            Vec3{player_.position.x, torsoY + torsoHalfHeight * 0.74f, player_.position.z} + torsoRight * (0.086f * sideSign) +
            up * armBreath + torsoForward * (armBreathForward + handSwing);
        const float swing = std::sin(phase + armSwingPhase) * (0.038f * walkIntensity);
        const Vec3 armDir = normalize((up * -0.86f) + torsoForward * (0.22f + swing * 1.05f));
        const Vec3 elbowDir = normalize(armDir + torsoRight * (0.07f * sideSign) - torsoForward * 0.10f);
        const Vec3 forearmDir = normalize(armDir - torsoRight * (0.05f * sideSign) - torsoForward * 0.05f);
        const Vec3 elbow = shoulder + elbowDir * 0.176f - torsoForward * 0.028f;
        const Vec3 wrist = elbow + forearmDir * 0.156f;

        glColor3f(rCol * 0.72f, gCol * 0.72f, bCol * 0.72f);
        drawSegmentBox(shoulder, elbow, torsoForward, 0.022f, 0.022f); // upper arm
        glColor3f(rCol * 0.78f, gCol * 0.78f, bCol * 0.78f);
        drawSegmentBox(elbow, wrist, torsoForward, 0.019f, 0.019f); // forearm

        const Vec3 palmForward = normalize(forearmDir + up * -0.03f);
        const Vec3 palmRight = torsoRight * sideSign;
        Vec3 palmUp = normalize(cross(palmRight, palmForward));
        if (length(palmUp) < 1e-4f) {
            palmUp = up;
        }
        const Vec3 palmCenter = wrist + palmForward * 0.026f + palmUp * 0.008f;
        glColor3f(rCol * 0.88f, gCol * 0.88f, bCol * 0.88f);
        drawOrientedBox(palmCenter, palmRight, palmUp, palmForward, 0.034f, 0.022f, 0.028f); // palm
    };

    drawArmAndFist(-1.0f, 0.0f, 0.82f, 0.24f, 0.24f);
    drawArmAndFist(1.0f, 3.1415926f, 0.82f, 0.24f, 0.24f);
}

void Game::renderLocalPlayerThirdPerson(const Player& camera, int w, int h) const {
    const float fovY = 1.0f;
    const float aspect = static_cast<float>(w) / static_cast<float>(h);
    const float nearPlane = 0.05f;
    const float farPlane = 220.0f;
    const float f = 1.0f / std::tan(fovY * 0.5f);
    const float m00 = f / aspect;
    const float m11 = f;
    const float m22 = (farPlane + nearPlane) / (nearPlane - farPlane);
    const float m23 = (2.0f * farPlane * nearPlane) / (nearPlane - farPlane);

    GLfloat proj[16] = {
        m00, 0.0f, 0.0f, 0.0f,
        0.0f, m11, 0.0f, 0.0f,
        0.0f, 0.0f, m22, -1.0f,
        0.0f, 0.0f, m23, 0.0f,
    };

    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(proj);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glRotatef(-camera.pitch * 57.2958f, 1.0f, 0.0f, 0.0f);
    glRotatef(-camera.yaw * 57.2958f, 0.0f, 1.0f, 0.0f);
    glTranslatef(-camera.position.x, -camera.position.y, -camera.position.z);

    float projMat[16];
    float mvMat[16];
    glGetFloatv(GL_PROJECTION_MATRIX, projMat);
    glGetFloatv(GL_MODELVIEW_MATRIX, mvMat);

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    const Vec3 up{0.0f, 1.0f, 0.0f};
    const Vec3 faceForward{-std::sin(player_.yaw), 0.0f, -std::cos(player_.yaw)};
    Vec3 bodyForward = normalize(localLegFacingDir_);
    if (length(bodyForward) < 1e-4f) {
        bodyForward = faceForward;
    }

    const Vec3 bodyRight = normalize(cross(bodyForward, up));
    const Vec3 pelvis{player_.position.x, player_.position.y + 0.63f + breathBodyYOffset_, player_.position.z};

    const float walkIntensity = std::clamp(localMoveSpeed_ / std::max(0.001f, kMoveSpeed), 0.0f, 1.0f);
    const Vec3 gaitDir = normalize(localFootDir_);
    const Vec3 stepTravelDir = gaitDir;
    Vec3 footFacingDir = normalize(localLegFacingDir_);
    if (length(footFacingDir) < 1e-4f) {
        footFacingDir = bodyForward;
    }
    Vec3 footRightBasis = normalize(cross(footFacingDir, up));
    if (length(footRightBasis) < 1e-4f) {
        footRightBasis = bodyRight;
    }
    const Vec3 hipRight = bodyRight;
    const float phase = localLegPhase_;
    const float stride = 0.165f * walkIntensity;
    const float liftAmp = 0.030f * walkIntensity;
    const float facingDot = std::clamp(dot(footFacingDir, faceForward), -1.0f, 1.0f);
    const float turnStrength = std::clamp((1.0f - facingDot) / 0.55f, 0.0f, 1.0f);
    const float startTurnDot = std::cos(kLegTurnStartDegrees * 0.0174532925f);
    const float turnInPlaceBlend = std::clamp((0.10f - localFrameMoveSpeed_) / 0.10f, 0.0f, 1.0f);
    const float turnOver = std::clamp((startTurnDot - facingDot) / (startTurnDot - 0.25f), 0.0f, 1.0f);
    const float turnInPlaceStrength = std::max(turnStrength, turnOver) * turnInPlaceBlend;
    const float turnDir = (cross(footFacingDir, faceForward).y >= 0.0f) ? 1.0f : -1.0f;
    const Vec3 torsoForward = bodyForward;
    const Vec3 torsoRight = bodyRight;
    const float hipOffset = 0.045f;
    const float thighLen = 0.31f;
    const float shinLen = 0.31f;
    const float footLen = 0.11f;
    const float footH = 0.035f;
    const float baseFootForward = 0.010f;
    const float footHalfW = 0.022f;

    const float leftSwing = std::sin(phase + 0.0f);
    const float rightSwing = std::sin(phase + 3.1415926f);
    const Vec3 leftFootXZ = (pelvis + hipRight * (-hipOffset)) + stepTravelDir * (baseFootForward + leftSwing * stride);
    const Vec3 rightFootXZ = (pelvis + hipRight * (hipOffset)) + stepTravelDir * (baseFootForward + rightSwing * stride);
    const float leftGround = sampleSurfaceY(world_, kBlockSize, leftFootXZ.x, leftFootXZ.z, player_.position.y);
    const float rightGround = sampleSurfaceY(world_, kBlockSize, rightFootXZ.x, rightFootXZ.z, player_.position.y);
    const float groundDelta = std::clamp(rightGround - leftGround, -0.12f, 0.12f);
    const float avgGround = 0.5f * (leftGround + rightGround);
    const float pelvisBaseY = player_.position.y + 0.63f + breathBodyYOffset_;
    const float pelvisY = std::max(pelvisBaseY - 0.03f, avgGround + (thighLen + shinLen) - 0.02f);
    const Vec3 pelvisSynced{pelvis.x, pelvisY, pelvis.z};

    auto drawLeg = [&](float sideSign, float phaseOffset) {
        const float sideHipLift = std::clamp(sideSign * groundDelta * 0.28f, -0.05f, 0.05f);
        const Vec3 hip = pelvisSynced + hipRight * (hipOffset * sideSign) + up * sideHipLift;
        const float cycle = std::fmod((phase + phaseOffset) / (2.0f * 3.1415926f), 1.0f);
        const float normCycle = (cycle < 0.0f) ? (cycle + 1.0f) : cycle;
        const float stanceRatio = 0.66f;
        const float liftScale = isGrounded_ ? std::clamp((walkIntensity - 0.06f) / 0.94f, 0.0f, 1.0f) : 1.0f;
        float footForwardOffset = 0.0f;
        float lift = 0.0f;
        if (normCycle < stanceRatio) {
            const float t = normCycle / stanceRatio;
            footForwardOffset = (0.62f - 1.24f * t) * stride;
            lift = 0.0f;
        } else {
            const float t = (normCycle - stanceRatio) / (1.0f - stanceRatio);
            footForwardOffset = (-0.62f + 1.24f * t) * stride;
            lift = std::sin(t * 3.1415926f) * (liftAmp * 0.85f) * liftScale;
        }
        const float turnLiftPhase = std::sin(localTurnStepPhase_ + phaseOffset);
        const float turnLift = std::max(0.0f, turnLiftPhase) * (0.032f * turnInPlaceStrength);
        lift += turnLift;
        const Vec3 turnSideOffset = hipRight * (turnDir * 0.030f * turnInPlaceStrength);
        const Vec3 footXZ = hip + turnSideOffset + stepTravelDir * (baseFootForward + footForwardOffset);
        const float fallbackY = player_.position.y;
        const float groundCenter = sampleSurfaceY(world_, kBlockSize, footXZ.x, footXZ.z, fallbackY);
        const float groundFront = sampleSurfaceY(world_, kBlockSize, footXZ.x + footFacingDir.x * (footLen * 0.5f),
                                                 footXZ.z + footFacingDir.z * (footLen * 0.5f), groundCenter);
        const float groundBack = sampleSurfaceY(world_, kBlockSize, footXZ.x - footFacingDir.x * (footLen * 0.5f),
                                                footXZ.z - footFacingDir.z * (footLen * 0.5f), groundCenter);
        const float groundRight = sampleSurfaceY(world_, kBlockSize, footXZ.x + footRightBasis.x * footHalfW,
                                                 footXZ.z + footRightBasis.z * footHalfW, groundCenter);
        const float groundLeft = sampleSurfaceY(world_, kBlockSize, footXZ.x - footRightBasis.x * footHalfW,
                                                footXZ.z - footRightBasis.z * footHalfW, groundCenter);
        const float groundRef = isGrounded_ ? groundCenter : (hip.y - (thighLen + shinLen) + 0.02f);
        float footY = groundRef + lift;
        footY = std::clamp(footY, hip.y - (thighLen + shinLen) + 0.005f, hip.y - 0.04f);
        const Vec3 footSole{footXZ.x, footY, footXZ.z};

        Vec3 kneeBendDir = footFacingDir;
        kneeBendDir = normalize(kneeBendDir + hipRight * (sideSign * 0.22f));
        if (length(kneeBendDir) < 1e-4f) {
            kneeBendDir = footFacingDir;
        }
        const float dx = dot(footSole - hip, kneeBendDir);
        const float dy = footSole.y - hip.y;
        float dist = std::sqrt(dx * dx + dy * dy);
        const float maxReach = thighLen + shinLen - 0.001f;
        dist = std::clamp(dist, 0.04f, maxReach);
        dist = std::clamp(dist * 0.72f + maxReach * 0.28f, 0.04f, maxReach);
        const float cosA = std::clamp((thighLen * thighLen + dist * dist - shinLen * shinLen) / (2.0f * thighLen * dist),
                                      -1.0f, 1.0f);
        const float baseAng = std::atan2(dy, dx);
        const float kneeAng = baseAng + std::acos(cosA);
        const Vec3 knee = hip + kneeBendDir * (std::cos(kneeAng) * thighLen) + up * (std::sin(kneeAng) * thighLen);

        glColor3f(0.34f, 0.30f, 0.24f);
        drawSegmentBox(hip, knee, hipRight, 0.028f, 0.028f);
        const float footPitch = std::clamp(std::atan2(groundFront - groundBack, footLen), -0.70f, 0.70f);
        const float footRoll = std::clamp(std::atan2(groundRight - groundLeft, footHalfW * 2.0f), -0.60f, 0.60f);
        Vec3 footForward = normalize(footFacingDir + up * std::tan(footPitch));
        if (length(footForward) < 1e-4f) {
            footForward = footFacingDir;
        }
        Vec3 footRight = normalize(cross(footForward, up));
        if (length(footRight) < 1e-4f) {
            footRight = footRightBasis;
        }
        Vec3 footUp = normalize(cross(footRight, footForward) + footRight * std::tan(footRoll));
        footRight = normalize(cross(footForward, footUp));
        const Vec3 ankle = footSole + footUp * footH;
        glColor3f(0.28f, 0.25f, 0.20f);
        drawSegmentBox(knee, ankle, hipRight, 0.024f, 0.024f);
        glColor3f(0.22f, 0.22f, 0.24f);
        const Vec3 footCenter = footSole + footUp * (footH * 0.5f) + footForward * (footLen * 0.12f);
        drawOrientedBox(footCenter, footRight, footUp, footForward, 0.030f, footH * 0.5f, footLen * 0.5f);
    };
    drawLeg(-1.0f, 0.0f);
    drawLeg(1.0f, 3.1415926f);

    BodyRenderer::drawTorsoAndHead(player_.position, breathBodyYOffset_, crouchAmount_,
                                   torsoRight, up, torsoForward, player_.yaw, player_.pitch);
    const float torsoY = player_.position.y + 0.74f + breathBodyYOffset_ - (kCrouchAnimDrop * crouchAmount_) * 1.05f;
    const float torsoHalfHeight = 0.16f;

    auto drawArmAndFist = [&](float sideSign, float armSwingPhase, float rCol, float gCol, float bCol) {
        const float armBreath = std::sin(breathPhase_ + armSwingPhase) * 0.003f;
        const float armBreathForward = std::sin(breathPhase_ + armSwingPhase + 0.8f) * 0.002f;
        const float handSwing = std::sin(phase + armSwingPhase) * (0.040f * walkIntensity);
        const Vec3 shoulder =
            Vec3{player_.position.x, torsoY + torsoHalfHeight * 0.74f, player_.position.z} + torsoRight * (0.086f * sideSign) +
            up * armBreath + torsoForward * (armBreathForward + handSwing);
        const float swing = std::sin(phase + armSwingPhase) * (0.038f * walkIntensity);
        const Vec3 armDir = normalize((up * -0.86f) + torsoForward * (0.22f + swing * 1.05f));
        const Vec3 elbowDir = normalize(armDir + torsoRight * (0.07f * sideSign) - torsoForward * 0.10f);
        const Vec3 forearmDir = normalize(armDir - torsoRight * (0.05f * sideSign) - torsoForward * 0.05f);
        const Vec3 elbow = shoulder + elbowDir * 0.176f - torsoForward * 0.028f;
        const Vec3 wrist = elbow + forearmDir * 0.156f;

        glColor3f(rCol * 0.72f, gCol * 0.72f, bCol * 0.72f);
        drawSegmentBox(shoulder, elbow, torsoForward, 0.022f, 0.022f);
        glColor3f(rCol * 0.78f, gCol * 0.78f, bCol * 0.78f);
        drawSegmentBox(elbow, wrist, torsoForward, 0.019f, 0.019f);

        const Vec3 palmForward = normalize(forearmDir + up * -0.03f);
        const Vec3 palmRight = torsoRight * sideSign;
        Vec3 palmUp = normalize(cross(palmRight, palmForward));
        if (length(palmUp) < 1e-4f) {
            palmUp = up;
        }
        const Vec3 palmCenter = wrist + palmForward * 0.026f + palmUp * 0.008f;
        glColor3f(rCol * 0.88f, gCol * 0.88f, bCol * 0.88f);
        drawOrientedBox(palmCenter, palmRight, palmUp, palmForward, 0.034f, 0.022f, 0.028f);
    };
    drawArmAndFist(-1.0f, 0.0f, 0.82f, 0.24f, 0.24f);
    drawArmAndFist(1.0f, 3.1415926f, 0.82f, 0.24f, 0.24f);
}

void Game::renderRemotePlayer(const Player& camera, int w, int h) const {
    if (!remoteVisible_) {
        return;
    }

    const float fovY = 1.0f;
    const float aspect = static_cast<float>(w) / static_cast<float>(h);
    const float nearPlane = 0.05f;
    const float farPlane = 220.0f;
    const float f = 1.0f / std::tan(fovY * 0.5f);
    const float m00 = f / aspect;
    const float m11 = f;
    const float m22 = (farPlane + nearPlane) / (nearPlane - farPlane);
    const float m23 = (2.0f * farPlane * nearPlane) / (nearPlane - farPlane);

    GLfloat proj[16] = {
        m00, 0.0f, 0.0f, 0.0f,
        0.0f, m11, 0.0f, 0.0f,
        0.0f, 0.0f, m22, -1.0f,
        0.0f, 0.0f, m23, 0.0f,
    };

    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(proj);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glRotatef(-camera.pitch * 57.2958f, 1.0f, 0.0f, 0.0f);
    glRotatef(-camera.yaw * 57.2958f, 0.0f, 1.0f, 0.0f);
    glTranslatef(-camera.position.x, -camera.position.y, -camera.position.z);

    float projMat[16];
    float mvMat[16];
    glGetFloatv(GL_PROJECTION_MATRIX, projMat);
    glGetFloatv(GL_MODELVIEW_MATRIX, mvMat);

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    const Vec3 up{0.0f, 1.0f, 0.0f};
    const Vec3 faceForward{-std::sin(remotePlayer_.yaw), 0.0f, -std::cos(remotePlayer_.yaw)};
    Vec3 bodyForward = normalize(remoteLegFacingDir_);
    if (length(bodyForward) < 1e-4f) {
        bodyForward = faceForward;
    }
    const Vec3 bodyRight = normalize(cross(bodyForward, up));

    const Vec3 remoteFeetBase = hasRemoteTarget_ ? remoteTargetPosition_ : remotePlayer_.position;
    float renderFeetY = remoteGrounded_ ? remoteAuthoritativeFeetY_ : remoteFeetBase.y;

    float sampledGroundY = renderFeetY;
    const float sampleRadius = std::max(kPlayerRadius * 0.9f, kBlockSize * 0.9f);
    const bool hasGroundSample =
        sampleFootprintGroundY(world_, kBlockSize, remoteFeetBase.x, remoteFeetBase.z, sampleRadius, sampledGroundY);
    if (hasGroundSample) {
        const float yToGround = remoteFeetBase.y - sampledGroundY;
        const bool nearGround = yToGround < (kBlockSize * 2.8f);
        if (remoteGrounded_ || nearGround) {
            // Visual lock to terrain unless remote player is clearly airborne.
            renderFeetY = sampledGroundY;
        }
    }

    Vec3 renderPos = remotePlayer_.position;
    if (hasRemoteTarget_) {
        // Use latest network horizontal position so body and sampled ground stay consistent.
        renderPos.x = remoteTargetPosition_.x;
        renderPos.z = remoteTargetPosition_.z;
    }
    renderPos.y = renderFeetY;

    const float crouchDrop = kCrouchAnimDrop * remoteCrouchAmount_;
    const float hipWidth = 0.045f;
    const float hipY = renderPos.y + 0.63f + remoteBreathBodyYOffset_ - crouchDrop;
    const float thighLen = 0.31f * (1.0f - 0.18f * remoteCrouchAmount_);
    const float shinLen = 0.31f * (1.0f - 0.18f * remoteCrouchAmount_);
    const float footLen = 0.11f;
    const float footH = 0.035f;
    const float walkIntensity = std::clamp(remoteMoveSpeed_ / std::max(0.001f, kMoveSpeed), 0.0f, 1.0f);
    const Vec3 gaitDir = normalize(remoteFootDir_);
    const Vec3 stepTravelDir = gaitDir;
    Vec3 footFacingDir = normalize(remoteLegFacingDir_);
    if (length(footFacingDir) < 1e-4f) {
        footFacingDir = bodyForward;
    }
    Vec3 footRightBasis = normalize(cross(footFacingDir, up));
    if (length(footRightBasis) < 1e-4f) {
        footRightBasis = bodyRight;
    }
    const Vec3 hipRight = bodyRight;
    const float phase = remoteLegPhase_;
    const float stride = 0.165f * walkIntensity;
    const float liftAmp = 0.030f * walkIntensity;
    const float facingDot = std::clamp(dot(footFacingDir, faceForward), -1.0f, 1.0f);
    const float turnStrength = std::clamp((1.0f - facingDot) / 0.55f, 0.0f, 1.0f);
    const float startTurnDot = std::cos(kLegTurnStartDegrees * 0.0174532925f);
    const float turnInPlaceBlend = std::clamp((0.10f - remoteFrameMoveSpeed_) / 0.10f, 0.0f, 1.0f);
    const float turnOver = std::clamp((startTurnDot - facingDot) / (startTurnDot - 0.25f), 0.0f, 1.0f);
    const float turnInPlaceStrength = std::max(turnStrength, turnOver) * turnInPlaceBlend;
    const float turnDir = (cross(footFacingDir, faceForward).y >= 0.0f) ? 1.0f : -1.0f;
    const Vec3 renderBodyForward = bodyForward;
    const Vec3 renderBodyRight = bodyRight;
    const float baseFootForward = 0.010f;
    const float footHalfW = 0.022f;

    const float leftSwing = std::sin(phase + 0.0f);
    const float rightSwing = std::sin(phase + 3.1415926f);
    const Vec3 pelvisBase{renderPos.x, hipY, renderPos.z};
    const Vec3 leftFootXZ = (pelvisBase + hipRight * (-hipWidth)) + stepTravelDir * (baseFootForward + leftSwing * stride);
    const Vec3 rightFootXZ = (pelvisBase + hipRight * (hipWidth)) + stepTravelDir * (baseFootForward + rightSwing * stride);
    const float leftGround = sampleSurfaceY(world_, kBlockSize, leftFootXZ.x, leftFootXZ.z, renderFeetY);
    const float rightGround = sampleSurfaceY(world_, kBlockSize, rightFootXZ.x, rightFootXZ.z, renderFeetY);
    const float groundDelta = std::clamp(rightGround - leftGround, -0.12f, 0.12f);
    const float avgGround = 0.5f * (leftGround + rightGround);
    const float pelvisY = std::max(hipY - 0.03f, avgGround + (thighLen + shinLen) - 0.02f);
    const Vec3 pelvisSynced{renderPos.x, pelvisY, renderPos.z};

    auto solveLeg = [&](float sideSign, float phaseOffset, float rCol, float gCol, float bCol) {
        const float sideHipLift = std::clamp(sideSign * groundDelta * 0.28f, -0.05f, 0.05f);
        const Vec3 hip = pelvisSynced + hipRight * (hipWidth * sideSign) + up * sideHipLift;
        const float cycle = std::fmod((phase + phaseOffset) / (2.0f * 3.1415926f), 1.0f);
        const float normCycle = (cycle < 0.0f) ? (cycle + 1.0f) : cycle;
        const float stanceRatio = 0.66f;
        const float liftScale = remoteGrounded_ ? std::clamp((walkIntensity - 0.06f) / 0.94f, 0.0f, 1.0f) : 1.0f;
        float footForwardOffset = 0.0f;
        float lift = 0.0f;
        if (normCycle < stanceRatio) {
            const float t = normCycle / stanceRatio;
            footForwardOffset = (0.62f - 1.24f * t) * stride;
            lift = 0.0f;
        } else {
            const float t = (normCycle - stanceRatio) / (1.0f - stanceRatio);
            footForwardOffset = (-0.62f + 1.24f * t) * stride;
            lift = std::sin(t * 3.1415926f) * (liftAmp * 0.85f) * liftScale;
        }
        const float turnLiftPhase = std::sin(remoteTurnStepPhase_ + phaseOffset);
        const float turnLift = std::max(0.0f, turnLiftPhase) * (0.032f * turnInPlaceStrength);
        lift += turnLift;
        const Vec3 turnSideOffset = hipRight * (turnDir * 0.030f * turnInPlaceStrength);
        const Vec3 footXZ = hip + turnSideOffset + stepTravelDir * (baseFootForward + footForwardOffset);
        const float fallbackY = renderFeetY;
        const float groundCenter = sampleSurfaceY(world_, kBlockSize, footXZ.x, footXZ.z, fallbackY);
        const float groundFront = sampleSurfaceY(world_, kBlockSize, footXZ.x + footFacingDir.x * (footLen * 0.5f),
                                                 footXZ.z + footFacingDir.z * (footLen * 0.5f), groundCenter);
        const float groundBack = sampleSurfaceY(world_, kBlockSize, footXZ.x - footFacingDir.x * (footLen * 0.5f),
                                                footXZ.z - footFacingDir.z * (footLen * 0.5f), groundCenter);
        const float groundRight = sampleSurfaceY(world_, kBlockSize, footXZ.x + footRightBasis.x * footHalfW,
                                                 footXZ.z + footRightBasis.z * footHalfW, groundCenter);
        const float groundLeft = sampleSurfaceY(world_, kBlockSize, footXZ.x - footRightBasis.x * footHalfW,
                                                footXZ.z - footRightBasis.z * footHalfW, groundCenter);
        const float groundRef = remoteGrounded_ ? groundCenter : (hip.y - (thighLen + shinLen) + 0.02f);
        float footY = groundRef + lift;
        footY = std::clamp(footY, hip.y - (thighLen + shinLen) + 0.005f, hip.y - 0.04f);
        const Vec3 footSole{footXZ.x, footY, footXZ.z};

        Vec3 kneeBendDir = footFacingDir;
        kneeBendDir = normalize(kneeBendDir + hipRight * (sideSign * 0.22f));
        if (length(kneeBendDir) < 1e-4f) {
            kneeBendDir = footFacingDir;
        }
        const float dx = dot(footSole - hip, kneeBendDir);
        const float dy = footSole.y - hip.y;
        float dist = std::sqrt(dx * dx + dy * dy);
        const float maxReach = thighLen + shinLen - 0.001f;
        dist = std::clamp(dist, 0.04f, maxReach);
        // Keep knees a bit straighter by biasing leg extension toward max reach.
        dist = std::clamp(dist * 0.72f + maxReach * 0.28f, 0.04f, maxReach);

        const float cosA = std::clamp((thighLen * thighLen + dist * dist - shinLen * shinLen) / (2.0f * thighLen * dist),
                                      -1.0f, 1.0f);
        const float baseAng = std::atan2(dy, dx);
        const float kneeAng = baseAng + std::acos(cosA);
        const Vec3 knee = hip + kneeBendDir * (std::cos(kneeAng) * thighLen) + up * (std::sin(kneeAng) * thighLen);

        glColor3f(rCol * 0.85f, gCol * 0.85f, bCol * 0.85f);
        drawSegmentBox(hip, knee, hipRight, 0.028f, 0.028f); // thigh

        const float footPitch = std::clamp(std::atan2(groundFront - groundBack, footLen), -0.70f, 0.70f);
        const float footRoll = std::clamp(std::atan2(groundRight - groundLeft, footHalfW * 2.0f), -0.60f, 0.60f);
        Vec3 footForward = normalize(footFacingDir + up * std::tan(footPitch));
        if (length(footForward) < 1e-4f) {
            footForward = footFacingDir;
        }
        Vec3 footRight = normalize(cross(footForward, up));
        if (length(footRight) < 1e-4f) {
            footRight = footRightBasis;
        }
        Vec3 footUp = normalize(cross(footRight, footForward) + footRight * std::tan(footRoll));
        footRight = normalize(cross(footForward, footUp));
        const Vec3 ankle = footSole + footUp * footH;
        glColor3f(rCol, gCol, bCol);
        drawSegmentBox(knee, ankle, hipRight, 0.024f, 0.024f); // leg
        const Vec3 footCenter = footSole + footUp * (footH * 0.5f) + footForward * (footLen * 0.12f);
        glColor3f(rCol * 0.90f, gCol * 0.90f, bCol * 0.90f);
        drawOrientedBox(footCenter, footRight, footUp, footForward, 0.030f, footH * 0.5f, footLen * 0.5f); // foot
    };

    BodyRenderer::drawTorsoAndHead(renderPos, remoteBreathBodyYOffset_, remoteCrouchAmount_,
                                   renderBodyRight, up, renderBodyForward, remotePlayer_.yaw, remotePlayer_.pitch);
    const float torsoY = renderPos.y + 0.74f + remoteBreathBodyYOffset_ - (kCrouchAnimDrop * remoteCrouchAmount_) * 1.05f;
    const float torsoHalfHeight = 0.16f;

    auto drawArmAndFist = [&](float sideSign, float armSwingPhase, float rCol, float gCol, float bCol) {
        const float armBreath = std::sin(remoteBreathPhase_ + armSwingPhase) * 0.003f;
        const float armBreathForward = std::sin(remoteBreathPhase_ + armSwingPhase + 0.8f) * 0.002f;
        const float handSwing = std::sin(phase + armSwingPhase) * (0.040f * walkIntensity);
        const Vec3 shoulder =
            Vec3{renderPos.x, torsoY + torsoHalfHeight * 0.74f, renderPos.z} + renderBodyRight * (0.086f * sideSign) +
            up * armBreath + renderBodyForward * (armBreathForward + handSwing);
        const float swing = std::sin(phase + armSwingPhase) * (0.038f * walkIntensity);
        const Vec3 armDir = normalize((up * -0.86f) + renderBodyForward * (0.22f + swing * 1.05f));
        const Vec3 elbowDir = normalize(armDir + renderBodyRight * (0.07f * sideSign) - renderBodyForward * 0.10f);
        const Vec3 forearmDir = normalize(armDir - renderBodyRight * (0.05f * sideSign) - renderBodyForward * 0.05f);
        const Vec3 elbow = shoulder + elbowDir * 0.176f - renderBodyForward * 0.028f;
        const Vec3 wrist = elbow + forearmDir * 0.156f;

        glColor3f(rCol * 0.72f, gCol * 0.72f, bCol * 0.72f);
        drawSegmentBox(shoulder, elbow, renderBodyForward, 0.022f, 0.022f); // upper arm
        glColor3f(rCol * 0.78f, gCol * 0.78f, bCol * 0.78f);
        drawSegmentBox(elbow, wrist, renderBodyForward, 0.019f, 0.019f); // forearm

        const Vec3 palmForward = normalize(forearmDir + up * -0.03f);
        const Vec3 palmRight = renderBodyRight * sideSign;
        Vec3 palmUp = normalize(cross(palmRight, palmForward));
        if (length(palmUp) < 1e-4f) {
            palmUp = up;
        }
        const Vec3 palmCenter = wrist + palmForward * 0.026f + palmUp * 0.008f;
        glColor3f(rCol * 0.88f, gCol * 0.88f, bCol * 0.88f);
        drawOrientedBox(palmCenter, palmRight, palmUp, palmForward, 0.034f, 0.022f, 0.028f); // palm
    };

    drawArmAndFist(-1.0f, 0.0f, 0.82f, 0.24f, 0.24f);
    drawArmAndFist(1.0f, 3.1415926f, 0.82f, 0.24f, 0.24f);

    solveLeg(-1.0f, 0.0f, 0.88f, 0.26f, 0.26f);
    solveLeg(1.0f, 3.1415926f, 0.94f, 0.30f, 0.30f);

    const float bend = std::clamp(remoteCrouchAmount_, 0.0f, 1.0f) * 0.35f;
    const Vec3 bendForward = normalize(renderBodyForward * std::cos(bend) + up * -std::sin(bend));
    const Vec3 bendUp = normalize(cross(renderBodyRight, bendForward));
    const Vec3 upperPivot{renderPos.x, torsoY + torsoHalfHeight * 0.10f, renderPos.z};
    const Vec3 upperCenter = upperPivot + bendUp * (torsoHalfHeight * 0.45f);
    const Vec3 neckTop = upperCenter + bendUp * (torsoHalfHeight * 0.55f + 0.065f);
    const Vec3 headLookForward = normalize(Vec3{
        -std::sin(remotePlayer_.yaw) * std::cos(remotePlayer_.pitch),
        std::sin(remotePlayer_.pitch),
        -std::cos(remotePlayer_.yaw) * std::cos(remotePlayer_.pitch),
    });
    Vec3 headRight = normalize(cross(headLookForward, up));
    if (length(headRight) < 1e-4f) {
        headRight = renderBodyRight;
    }
    Vec3 headUp = normalize(cross(headRight, headLookForward));
    if (length(headUp) < 1e-4f) {
        headUp = up;
    }
    const Vec3 nameWorldPos = neckTop + headUp * (0.058f + 0.070f + 0.02f);

    // Debug: mark computed name anchor in world space.
    glColor3f(0.10f, 1.0f, 0.20f);
    drawOrientedBox(nameWorldPos, headRight, headUp, headLookForward, 0.015f, 0.015f, 0.015f);
    float nameScreenX = 0.0f;
    float nameScreenY = 0.0f;
    if (projectToScreenWithMatrices(nameWorldPos, projMat, mvMat, w, h, nameScreenX, nameScreenY)) {
        const char* nameText = remotePlayerName_.empty() ? "PLAYER" : remotePlayerName_.c_str();
        const float scale = 1.6f;
        const int len = static_cast<int>(std::strlen(nameText));
        const float textWidth = (static_cast<float>(len) * 6.0f - 1.0f) * scale;
        const float pad = 4.0f;
        const float boxW = textWidth + pad * 2.0f;
        const float boxH = 14.0f + pad * 2.0f;
        const float boxX = nameScreenX - boxW * 0.5f;
        const float boxY = nameScreenY - boxH - 4.0f;
        begin2D(w, h);
        glColor3f(0.10f, 0.14f, 0.22f);
        glBegin(GL_QUADS);
        glVertex2f(boxX, boxY);
        glVertex2f(boxX + boxW, boxY);
        glVertex2f(boxX + boxW, boxY + boxH);
        glVertex2f(boxX, boxY + boxH);
        glEnd();
        glColor3f(0.78f, 0.84f, 0.94f);
        glBegin(GL_LINE_LOOP);
        glVertex2f(boxX, boxY);
        glVertex2f(boxX + boxW, boxY);
        glVertex2f(boxX + boxW, boxY + boxH);
        glVertex2f(boxX, boxY + boxH);
        glEnd();
        glColor3f(0.78f, 0.84f, 0.94f);
        glBegin(GL_LINES);
        glVertex2f(nameScreenX, boxY + boxH);
        glVertex2f(nameScreenX, nameScreenY + 2.0f);
        glEnd();
        drawText2D(boxX + pad, boxY + pad, nameText, scale, 0.95f, 0.97f, 1.0f);
        end2D();
    }
}

void Game::syncMultiplayer() {
    if (mode_ == PlayMode::SinglePlayer) {
        return;
    }

    network_.poll();
    if (!network_.isConnected()) {
        if (SDL_GetTicks() - lastRemoteUpdateTicks_ > 2000) {
            remoteVisible_ = false;
            remoteGrounded_ = false;
            remoteAuthoritativeFeetY_ = 0.0f;
            hasRemoteTarget_ = false;
            remoteMoveSpeed_ = 0.0f;
            remoteFrameMoveSpeed_ = 0.0f;
            remoteMoveDir_ = {0.0f, 0.0f, -1.0f};
            remoteFootDir_ = {0.0f, 0.0f, -1.0f};
            remoteLegFacingDir_ = {0.0f, 0.0f, -1.0f};
            remoteLegPhase_ = 0.0f;
            remoteTurnStepPhase_ = 0.0f;
            remoteBreathPhase_ = 1.3f;
            remoteBreathBodyYOffset_ = 0.0f;
            hasLastRemotePosition_ = false;
        }
        return;
    }

    float sendFeetY = player_.position.y;
    if (isGrounded_) {
        const float sampleRadius = std::max(kPlayerRadius * 0.9f, kBlockSize * 0.9f);
        float sampledGroundY = sendFeetY;
        if (sampleFootprintGroundY(world_, kBlockSize, player_.position.x, player_.position.z, sampleRadius, sampledGroundY)) {
            sendFeetY = sampledGroundY;
        }
    }

    NetPlayerPacket out{};
    out.x = player_.position.x;
    out.y = player_.position.y;
    out.z = player_.position.z;
    out.feetY = sendFeetY;
    out.yaw = player_.yaw;
    out.pitch = player_.pitch;
    out.moveSpeed = localMoveSpeed_;
    out.frameMoveSpeed = localFrameMoveSpeed_;
    out.footDirX = localFootDir_.x;
    out.footDirY = localFootDir_.y;
    out.footDirZ = localFootDir_.z;
    out.legFacingX = localLegFacingDir_.x;
    out.legFacingY = localLegFacingDir_.y;
    out.legFacingZ = localLegFacingDir_.z;
    out.legPhase = localLegPhase_;
    out.turnStepPhase = localTurnStepPhase_;
    out.grounded = static_cast<uint8_t>(isGrounded_ ? 1 : 0);
    out.crouched = static_cast<uint8_t>(isCrouching_ ? 1 : 0);
    std::snprintf(out.name, sizeof(out.name), "%s", playerName_.c_str());
    (void)network_.sendData(&out, sizeof(out));

    for (;;) {
        NetPlayerPacket in{};
        const int rc = network_.recvData(&in, sizeof(in));
        if (rc <= 0) {
            break;
        }
        if (rc == static_cast<int>(sizeof(in))) {
            const Vec3 newPos{in.x, in.y, in.z};
            const uint32_t nowTicks = SDL_GetTicks();
            if (hasLastRemotePosition_ && lastRemoteUpdateTicks_ > 0 && nowTicks > lastRemoteUpdateTicks_) {
                const float dt = static_cast<float>(nowTicks - lastRemoteUpdateTicks_) / 1000.0f;
                if (dt > 0.0001f) {
                    const float dx = newPos.x - lastRemotePosition_.x;
                    const float dz = newPos.z - lastRemotePosition_.z;
                    const float speed = std::sqrt(dx * dx + dz * dz) / dt;
                    remoteFrameMoveSpeed_ = speed;
                    remoteMoveSpeed_ = remoteMoveSpeed_ * 0.70f + speed * 0.30f;
                    if (speed > 0.0001f) {
                        Vec3 dir = normalize(Vec3{dx, 0.0f, dz});
                        remoteMoveDir_ = normalize(remoteMoveDir_ * 0.65f + dir * 0.35f);
                    }
                }
            }
            // Authoritative animation sync from sender (first-person side).
            remoteMoveSpeed_ = std::max(0.0f, in.moveSpeed);
            remoteFrameMoveSpeed_ = std::max(0.0f, in.frameMoveSpeed);
            remoteFootDir_ = normalize(Vec3{in.footDirX, in.footDirY, in.footDirZ});
            if (length(remoteFootDir_) < 1e-4f) {
                remoteFootDir_ = Vec3{0.0f, 0.0f, -1.0f};
            }
            remoteLegFacingDir_ = normalize(Vec3{in.legFacingX, in.legFacingY, in.legFacingZ});
            if (length(remoteLegFacingDir_) < 1e-4f) {
                remoteLegFacingDir_ = Vec3{0.0f, 0.0f, -1.0f};
            }
            remoteLegPhase_ = in.legPhase;
            while (remoteLegPhase_ > 6.2831853f) {
                remoteLegPhase_ -= 6.2831853f;
            }
            while (remoteLegPhase_ < 0.0f) {
                remoteLegPhase_ += 6.2831853f;
            }
            remoteTurnStepPhase_ = in.turnStepPhase;
            while (remoteTurnStepPhase_ > 6.2831853f) {
                remoteTurnStepPhase_ -= 6.2831853f;
            }
            while (remoteTurnStepPhase_ < 0.0f) {
                remoteTurnStepPhase_ += 6.2831853f;
            }
            lastRemotePosition_ = newPos;
            hasLastRemotePosition_ = true;
            remoteTargetPosition_ = newPos;
            remoteAuthoritativeFeetY_ = in.feetY;
            remoteTargetYaw_ = in.yaw;
            remoteTargetPitch_ = in.pitch;
            remoteGrounded_ = (in.grounded != 0);
            remoteCrouchTarget_ = (in.crouched != 0) ? 1.0f : 0.0f;
            remotePlayerName_ = (in.name[0] != '\0') ? std::string(in.name) : std::string("PLAYER");
            if (!hasRemoteTarget_) {
                remotePlayer_.position = newPos;
                remotePlayer_.yaw = in.yaw;
                remotePlayer_.pitch = in.pitch;
            }
            hasRemoteTarget_ = true;
            remoteVisible_ = true;
            lastRemoteUpdateTicks_ = nowTicks;
        }
    }
}

void Game::renderButton(const Button& button, bool hovered) const {
    const float bgR = hovered ? 0.34f : 0.18f;
    const float bgG = hovered ? 0.50f : 0.28f;
    const float bgB = hovered ? 0.75f : 0.45f;
    const float brR = hovered ? 0.76f : 0.58f;
    const float brG = hovered ? 0.85f : 0.70f;
    const float brB = hovered ? 1.00f : 0.86f;

    glColor3f(bgR, bgG, bgB);
    glBegin(GL_QUADS);
    glVertex2f(button.x, button.y);
    glVertex2f(button.x + button.w, button.y);
    glVertex2f(button.x + button.w, button.y + button.h);
    glVertex2f(button.x, button.y + button.h);
    glEnd();

    glColor3f(brR, brG, brB);
    glBegin(GL_LINE_LOOP);
    glVertex2f(button.x, button.y);
    glVertex2f(button.x + button.w, button.y);
    glVertex2f(button.x + button.w, button.y + button.h);
    glVertex2f(button.x, button.y + button.h);
    glEnd();

    const int len = static_cast<int>(std::strlen(button.label));
    const float scale = 2.2f;
    const float textWidth = (static_cast<float>(len) * 6.0f - 1.0f) * scale;
    const float tx = button.x + (button.w - textWidth) * 0.5f;
    const float ty = button.y + (button.h - (7.0f * scale)) * 0.5f;
    drawText2D(tx, ty, button.label, scale, 0.95f, 0.97f, 1.0f);
}

bool Game::isButtonHovered(const Button& button) const {
    int mx = 0;
    int my = 0;
    SDL_GetMouseState(&mx, &my);
    return isPointInButton(mx, my, button);
}

bool Game::isPointInButton(int x, int y, const Button& button) const {
    return static_cast<float>(x) >= button.x && static_cast<float>(x) <= (button.x + button.w) &&
           static_cast<float>(y) >= button.y && static_cast<float>(y) <= (button.y + button.h);
}

void Game::begin2D(int w, int h) const {
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, static_cast<double>(w), static_cast<double>(h), 0.0, -1.0, 1.0);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
}

void Game::end2D() const {
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
}

void Game::drawText2D(float x, float y, const char* text, float scale, float r, float g, float b) const {
    glColor3f(r, g, b);

    float cursorX = x;
    for (const char* p = text; *p != '\0'; ++p) {
        const auto glyph = glyphFor(*p);

        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if ((glyph[row] >> (4 - col)) & 1) {
                    const float x0 = cursorX + static_cast<float>(col) * scale;
                    const float y0 = y + static_cast<float>(row) * scale;
                    const float x1 = x0 + scale;
                    const float y1 = y0 + scale;
                    glBegin(GL_QUADS);
                    glVertex2f(x0, y0);
                    glVertex2f(x1, y0);
                    glVertex2f(x1, y1);
                    glVertex2f(x0, y1);
                    glEnd();
                }
            }
        }

        cursorX += 6.0f * scale;
    }
}

const char* Game::modeLabel() const {
    switch (mode_) {
        case PlayMode::SinglePlayer:
            return "MODE: SINGLE PLAYER";
        case PlayMode::Host:
            return "MODE: HOST";
        case PlayMode::Join:
            return "MODE: JOIN";
    }
    return "MODE: SINGLE PLAYER";
}

void Game::toggleFullscreen() {
    if (!window_) {
        return;
    }

    isFullscreen_ = !isFullscreen_;
    const Uint32 flag = isFullscreen_ ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0;
    if (SDL_SetWindowFullscreen(window_, flag) != 0) {
        SDL_Log("SDL_SetWindowFullscreen failed: %s", SDL_GetError());
        isFullscreen_ = !isFullscreen_;
    }
}

float Game::currentPlayerHeight() const {
    return isCrouching_ ? kCrouchHeight : kStandHeight;
}

float Game::currentEyeHeight() const {
    return isCrouching_ ? kCrouchEyeHeight : kStandEyeHeight;
}

bool Game::isSolidAtWorld(const Vec3& worldPos) const {
    const float invBlockSize = 1.0f / kBlockSize;
    const int vx = static_cast<int>(std::floor(worldPos.x * invBlockSize));
    const int vy = static_cast<int>(std::floor(worldPos.y * invBlockSize));
    const int vz = static_cast<int>(std::floor(worldPos.z * invBlockSize));
    return world_.isSolid(vx, vy, vz);
}

bool Game::collidesAt(const Vec3& feetPos, float playerHeight) const {
    constexpr float kEpsilon = 0.001f;
    const float minX = feetPos.x - kPlayerRadius;
    const float maxX = feetPos.x + kPlayerRadius - kEpsilon;
    const float minY = feetPos.y + kEpsilon;
    const float maxY = feetPos.y + playerHeight - kEpsilon;
    const float minZ = feetPos.z - kPlayerRadius;
    const float maxZ = feetPos.z + kPlayerRadius - kEpsilon;

    const float invBlockSize = 1.0f / kBlockSize;
    const int voxelMinX = static_cast<int>(std::floor(minX * invBlockSize));
    const int voxelMaxX = static_cast<int>(std::floor(maxX * invBlockSize));
    const int voxelMinY = static_cast<int>(std::floor(minY * invBlockSize));
    const int voxelMaxY = static_cast<int>(std::floor(maxY * invBlockSize));
    const int voxelMinZ = static_cast<int>(std::floor(minZ * invBlockSize));
    const int voxelMaxZ = static_cast<int>(std::floor(maxZ * invBlockSize));

    for (int vz = voxelMinZ; vz <= voxelMaxZ; ++vz) {
        for (int vy = voxelMinY; vy <= voxelMaxY; ++vy) {
            for (int vx = voxelMinX; vx <= voxelMaxX; ++vx) {
                if (world_.isSolid(vx, vy, vz)) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool Game::hasGroundContact(const Vec3& feetPos) const {
    const float probeY = feetPos.y - (kBlockSize * 0.20f);
    const float sampleRadius = std::max(0.0f, kPlayerRadius - (kBlockSize * 0.30f));
    const std::array<Vec3, 5> samples{
        Vec3{feetPos.x, probeY, feetPos.z},
        Vec3{feetPos.x - sampleRadius, probeY, feetPos.z - sampleRadius},
        Vec3{feetPos.x + sampleRadius, probeY, feetPos.z - sampleRadius},
        Vec3{feetPos.x - sampleRadius, probeY, feetPos.z + sampleRadius},
        Vec3{feetPos.x + sampleRadius, probeY, feetPos.z + sampleRadius},
    };

    if (isSolidAtWorld(samples[0])) {
        return true;
    }

    int cornerHits = 0;
    for (std::size_t i = 1; i < samples.size(); ++i) {
        if (isSolidAtWorld(samples[i])) {
            ++cornerHits;
        }
    }
    return cornerHits >= 1;
}

bool Game::hasJumpHeadroom(const Vec3& feetPos, float playerHeight) const {
    const float probeY = feetPos.y + playerHeight + (kBlockSize * 0.24f);
    const float sampleRadius = std::max(0.0f, kPlayerRadius - (kBlockSize * 0.55f));
    const std::array<Vec3, 5> samples{
        Vec3{feetPos.x, probeY, feetPos.z},
        Vec3{feetPos.x - sampleRadius, probeY, feetPos.z - sampleRadius},
        Vec3{feetPos.x + sampleRadius, probeY, feetPos.z - sampleRadius},
        Vec3{feetPos.x - sampleRadius, probeY, feetPos.z + sampleRadius},
        Vec3{feetPos.x + sampleRadius, probeY, feetPos.z + sampleRadius},
    };

    for (const Vec3& sample : samples) {
        if (isSolidAtWorld(sample)) {
            return false;
        }
    }
    return true;
}

bool Game::hasStandingRoom(const Vec3& feetPos) const {
    return !collidesAt(feetPos, kStandHeight);
}

Vec3 Game::findSpawnPosition() const {
    const float centerX = 0.0f;
    const float centerZ = 0.0f;
    const float topY = static_cast<float>(world_.height()) * kBlockSize - kStandHeight - 0.1f;
    const float bottomY = 0.1f;

    for (int ring = 0; ring <= 8; ++ring) {
        for (int dz = -ring; dz <= ring; ++dz) {
            for (int dx = -ring; dx <= ring; ++dx) {
                const float x = centerX + static_cast<float>(dx) * kBlockSize;
                const float z = centerZ + static_cast<float>(dz) * kBlockSize;

                for (float y = topY; y >= bottomY; y -= 0.1f) {
                    const Vec3 feet{x, y, z};
                    const Vec3 below{x, y - 0.06f, z};
                    if (!collidesAt(feet, kStandHeight) && isSolidAtWorld(below)) {
                        return feet;
                    }
                }
            }
        }
    }

    return {centerX, topY, centerZ};
}

void Game::cleanup() {
    if (glContext_) {
        SDL_GL_DeleteContext(glContext_);
        glContext_ = nullptr;
    }
    if (window_) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
    SDL_Quit();
}

} // namespace hyxel
