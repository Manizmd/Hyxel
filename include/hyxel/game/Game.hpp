#pragma once

#include <SDL2/SDL.h>

#include "hyxel/game/Player.hpp"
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

    SDL_Window* window_ = nullptr;
    SDL_GLContext glContext_ = nullptr;

    VoxelWorld world_;
    ChunkMeshRenderer renderer_;
    Player player_;

    bool running_ = true;
    bool isFullscreen_ = false;
    Scene scene_ = Scene::MainMenu;
    PlayMode mode_ = PlayMode::SinglePlayer;

    float verticalVelocity_ = 0.0f;
    bool isGrounded_ = false;
    bool isCrouching_ = false;

    float fpsAccum_ = 0.0f;
    int fpsFrames_ = 0;
    int displayedFps_ = 0;
    bool leftMouseWasDown_ = false;

    void processInput(float dt);
    void update(float dt);
    void render();
    void cleanup();
    void toggleFullscreen();
    void startGame(PlayMode mode);
    void setMouseCaptured(bool captured);

    void renderMainMenu(int w, int h);
    void renderPlayMenu(int w, int h);
    void renderHud(int w, int h);
    void renderButton(const Button& button, bool hovered) const;
    bool isButtonHovered(const Button& button) const;
    bool isPointInButton(int x, int y, const Button& button) const;
    void drawText2D(float x, float y, const char* text, float scale, float r, float g, float b) const;
    void begin2D(int w, int h) const;
    void end2D() const;
    const char* modeLabel() const;

    float currentPlayerHeight() const;
    float currentEyeHeight() const;
    bool isSolidAtWorld(const Vec3& worldPos) const;
    bool collidesAt(const Vec3& feetPos, float playerHeight) const;
    bool hasStandingRoom(const Vec3& feetPos) const;
    Vec3 findSpawnPosition() const;
};

} // namespace hyxel
