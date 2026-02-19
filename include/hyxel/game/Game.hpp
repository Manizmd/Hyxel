#pragma once

#include <memory>
#include <string>

#include <SDL2/SDL.h>

#include "hyxel/game/Player.hpp"
#include "hyxel/net/NetworkSession.hpp"
#include "hyxel/render/SoftwareRenderer.hpp"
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
        SDL_Rect rect;
        const char* label;
    };

    enum class InputField {
        None,
        HostPort,
        JoinIp,
        JoinPort,
    };

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;

    VoxelWorld world_;
    Player player_;
    std::unique_ptr<SoftwareRenderer> softwareRenderer_;
    NetworkSession network_;

    bool running_ = true;
    bool leftMouseWasDown_ = false;
    bool isFullscreen_ = false;
    Scene scene_ = Scene::MainMenu;
    PlayMode mode_ = PlayMode::SinglePlayer;
    InputField activeInput_ = InputField::None;
    std::string hostPortInput_ = "25565";
    std::string joinIpInput_ = "127.0.0.1";
    std::string joinPortInput_ = "25565";
    std::string hostStatus_ = "OFFLINE";
    std::string joinStatus_ = "OFFLINE";
    float verticalVelocity_ = 0.0f;
    bool isGrounded_ = false;
    bool isCrouching_ = false;
    Vec3 lastSafePosition_{8.0f, 8.0f, 8.0f};
    bool hasLastSafePosition_ = false;

    void processInput(float dt);
    void processGameInput(float dt);
    void processMenuInput(int windowX, int windowY);
    void processMenuKey(const SDL_Event& event);
    void processMenuText(const SDL_Event& event);
    void update(float dt);
    void render();
    void renderMainMenu();
    void renderPlayMenu();
    void renderHostMenu();
    void renderJoinMenu();
    void renderGame();
    void cleanup();

    void startGame(PlayMode mode);
    void setMouseCaptured(bool captured);
    void setTextInputActive(bool active);
    void toggleFullscreen();
    uint16_t parsePortOrDefault(const std::string& text, uint16_t fallback) const;
    float currentPlayerHeight() const;
    float currentEyeHeight() const;
    bool isSolidAtWorld(const Vec3& worldPos) const;
    bool collidesAt(const Vec3& feetPos, float playerHeight) const;
    bool hasStandingRoom(const Vec3& feetPos) const;
    Vec3 findSpawnPosition() const;

    bool pointInRect(int x, int y, const SDL_Rect& rect) const;
    bool windowPointInLogicalRect(int windowX, int windowY, const SDL_Rect& logicalRect) const;
    bool isButtonHovered(const Button& button) const;
    void renderButton(const Button& button, bool hovered) const;
    void renderInputBox(const SDL_Rect& rect, const char* label, const std::string& value, bool active) const;
    void drawText(int x, int y, const char* text, SDL_Color color, int scale = 2) const;
    const char* modeLabel() const;
};

} // namespace hyxel
