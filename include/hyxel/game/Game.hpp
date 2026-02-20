#pragma once

#include <SDL2/SDL.h>
#include <string>

#include "hyxel/game/Player.hpp"
#include "hyxel/net/NetworkSession.hpp"
#include "hyxel/render/ChunkMeshRenderer.hpp"
#include "hyxel/world/VoxelWorld.hpp"

namespace hyxel {

class Game {
  public:
    Game();
    ~Game();

    bool initialize();
    int run();

  private:
    enum class Scene {
        MainMenu,
        PlayMenu,
        SettingsMenu,
        HostMenu,
        JoinMenu,
        InGame,
    };

    enum class PlayMode {
        SinglePlayer,
        Host,
        Join,
    };

    struct Button {
        float x;
        float y;
        float w;
        float h;
        const char* label;
    };

    enum class InputField {
        None,
        PlayerName,
        HostPort,
        JoinIp,
        JoinPort,
    };

    SDL_Window* window_ = nullptr;
    SDL_GLContext glContext_ = nullptr;

    VoxelWorld world_;
    ChunkMeshRenderer renderer_;
    Player player_;
    Player remotePlayer_;
    NetworkSession network_;

    bool running_ = true;
    bool isFullscreen_ = false;
    bool performanceMode_ = false;
    bool vsyncEnabled_ = false;
    int fpsLimitMode_ = 0;
    Scene scene_ = Scene::MainMenu;
    PlayMode mode_ = PlayMode::SinglePlayer;
    int renderDistanceChunks_ = 4;
    InputField activeInput_ = InputField::None;
    std::string hostPortInput_ = "25565";
    std::string joinIpInput_ = "127.0.0.1";
    std::string joinPortInput_ = "25565";
    std::string hostStatus_ = "OFFLINE";
    std::string joinStatus_ = "OFFLINE";
    std::string playerName_ = "PLAYER";
    std::string remotePlayerName_ = "PLAYER";

    float verticalVelocity_ = 0.0f;
    bool isGrounded_ = false;
    bool isCrouching_ = false;
    bool noclipEnabled_ = false;
    bool firstPersonView_ = true;

    float fpsAccum_ = 0.0f;
    int fpsFrames_ = 0;
    int displayedFps_ = 0;
    float perfStatsAccumulator_ = 0.0f;
    int ramUsedMb_ = -1;
    int ramTotalMb_ = -1;
    int gameRamUsedMb_ = -1;
    int cpuUsagePct_ = -1;
    int gameCpuUsagePct_ = -1;
    int gpuUsagePct_ = -1;
    int gpuUsageEstimatePct_ = -1;
    int gpuMemUsedMb_ = -1;
    int gpuMemTotalMb_ = -1;
    float renderTimeMsAvg_ = 0.0f;
    bool draggingRenderDistanceSlider_ = false;
    float climbCooldownSeconds_ = 0.0f;
    float climbCooldownTimer_ = 0.0f;
    bool leftMouseWasDown_ = false;
    bool remoteVisible_ = false;
    bool remoteGrounded_ = false;
    float remoteAuthoritativeFeetY_ = 0.0f;
    uint32_t lastRemoteUpdateTicks_ = 0;
    Vec3 remoteTargetPosition_{0.0f, 0.0f, 0.0f};
    float remoteTargetYaw_ = 0.0f;
    float remoteTargetPitch_ = 0.0f;
    bool hasRemoteTarget_ = false;
    Vec3 lastRemotePosition_{0.0f, 0.0f, 0.0f};
    bool hasLastRemotePosition_ = false;
    float remoteMoveSpeed_ = 0.0f;
    float remoteFrameMoveSpeed_ = 0.0f;
    Vec3 remoteMoveDir_{0.0f, 0.0f, -1.0f};
    Vec3 remoteFootDir_{0.0f, 0.0f, -1.0f};
    Vec3 remoteLegFacingDir_{0.0f, 0.0f, -1.0f};
    float remoteLegPhase_ = 0.0f;
    float remoteTurnStepPhase_ = 0.0f;
    float remoteCrouchAmount_ = 0.0f;
    float remoteCrouchTarget_ = 0.0f;
    Vec3 lastLocalPosition_{0.0f, 0.0f, 0.0f};
    bool hasLastLocalPosition_ = false;
    float localMoveSpeed_ = 0.0f;
    float localFrameMoveSpeed_ = 0.0f;
    Vec3 localMoveDir_{0.0f, 0.0f, -1.0f};
    Vec3 localFootDir_{0.0f, 0.0f, -1.0f};
    Vec3 localLegFacingDir_{0.0f, 0.0f, -1.0f};
    float localLegPhase_ = 0.0f;
    float localTurnStepPhase_ = 0.0f;
    bool localFeetRotateWithMove_ = false;
    float walkBobYOffset_ = 0.0f;
    float walkBobPitchOffset_ = 0.0f;
    float walkBobYawOffset_ = 0.0f;
    float breathPhase_ = 0.0f;
    float breathYOffset_ = 0.0f;
    float breathPitchOffset_ = 0.0f;
    float breathBodyYOffset_ = 0.0f;
    float crouchAmount_ = 0.0f;
    float remoteBreathPhase_ = 1.3f;
    float remoteBreathBodyYOffset_ = 0.0f;
    float streamUpdateAccumulator_ = 0.0f;
    int stuckFrames_ = 0;
    Vec3 lastSafePosition_{0.0f, 0.0f, 0.0f};
    bool hasLastSafePosition_ = false;

    void processInput(float dt);
    void update(float dt);
    void render();
    void cleanup();
    void toggleFullscreen();
    void startGame(PlayMode mode);
    void applyRenderDistanceSetting();
    void applyVsyncSetting();
    int currentFpsLimit() const;
    void setMouseCaptured(bool captured);
    void setTextInputActive(bool active);
    uint16_t parsePortOrDefault(const std::string& text, uint16_t fallback) const;

    void renderMainMenu(int w, int h);
    void renderPlayMenu(int w, int h);
    void renderSettingsMenu(int w, int h);
    void renderHostMenu(int w, int h);
    void renderJoinMenu(int w, int h);
    void renderHud(int w, int h);
    void renderRemotePlayer(const Player& camera, int w, int h) const;
    void renderLocalPlayerThirdPerson(const Player& camera, int w, int h) const;
    void renderLocalPlayerLegs(int w, int h) const;
    void renderButton(const Button& button, bool hovered) const;
    bool isButtonHovered(const Button& button) const;
    bool isPointInButton(int x, int y, const Button& button) const;
    void updatePerformanceStats(float dt);
    void drawText2D(float x, float y, const char* text, float scale, float r, float g, float b) const;
    void begin2D(int w, int h) const;
    void end2D() const;
    const char* modeLabel() const;
    void syncMultiplayer();

    float currentPlayerHeight() const;
    float currentEyeHeight() const;
    bool isSolidAtWorld(const Vec3& worldPos) const;
    bool collidesAt(const Vec3& feetPos, float playerHeight) const;
    bool hasGroundContact(const Vec3& feetPos) const;
    bool hasJumpHeadroom(const Vec3& feetPos, float playerHeight) const;
    bool hasStandingRoom(const Vec3& feetPos) const;
    Vec3 findSpawnPosition() const;
};

} // namespace hyxel
