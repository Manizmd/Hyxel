#include "hyxel/game/Game.hpp"

#include <SDL2/SDL_opengl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cctype>
#include <cstring>

namespace hyxel {

namespace {

constexpr float kBlockSize = 0.015f;
constexpr float kPlayerRadius = 0.024f;
constexpr float kStandHeight = 0.72f;
constexpr float kCrouchHeight = 0.48f;
constexpr float kStandEyeHeight = 0.62f;
constexpr float kCrouchEyeHeight = 0.40f;
constexpr float kMoveSpeed = 0.92f;
constexpr float kCrouchMoveSpeed = 0.58f;
constexpr float kJumpSpeed = 1.15f;
constexpr float kGravity = 2.6f;
constexpr float kMaxFallSpeed = 3.8f;
constexpr float kStepHeight = 0.060f;
constexpr uint16_t kLocalPort = 25565;

struct NetPlayerPacket {
    float x;
    float y;
    float z;
    float yaw;
    float pitch;
};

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

} // namespace

Game::Game() : world_(64, 96, 64), renderer_(kBlockSize) {}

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

    window_ = SDL_CreateWindow("Hyxel", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 960, 540,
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

    SDL_GL_SetSwapInterval(1);

    world_.generateTerrain();
    applyRenderDistanceSetting();
    setMouseCaptured(false);
    setTextInputActive(false);
    return true;
}

int Game::run() {
    uint32_t lastTicks = SDL_GetTicks();

    while (running_) {
        const uint32_t currentTicks = SDL_GetTicks();
        float dt = static_cast<float>(currentTicks - lastTicks) / 1000.0f;
        lastTicks = currentTicks;
        dt = std::min(dt, 0.033f);

        processInput(dt);
        update(dt);
        render();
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
                continue;
            }

            if (scene_ == Scene::PlayMenu && event.key.keysym.sym == SDLK_ESCAPE) {
                scene_ = Scene::MainMenu;
                continue;
            }
            if (scene_ == Scene::SettingsMenu && event.key.keysym.sym == SDLK_ESCAPE) {
                scene_ = Scene::MainMenu;
                continue;
            }
            if ((scene_ == Scene::HostMenu || scene_ == Scene::JoinMenu) && event.key.keysym.sym == SDLK_ESCAPE) {
                scene_ = Scene::PlayMenu;
                activeInput_ = InputField::None;
                setTextInputActive(false);
                continue;
            }

            if ((scene_ == Scene::HostMenu || scene_ == Scene::JoinMenu) && event.key.keysym.sym == SDLK_BACKSPACE) {
                std::string* target = nullptr;
                if (activeInput_ == InputField::HostPort) {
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

        if ((scene_ == Scene::HostMenu || scene_ == Scene::JoinMenu) && event.type == SDL_TEXTINPUT) {
            std::string* target = nullptr;
            if (activeInput_ == InputField::HostPort) {
                target = &hostPortInput_;
            } else if (activeInput_ == InputField::JoinIp) {
                target = &joinIpInput_;
            } else if (activeInput_ == InputField::JoinPort) {
                target = &joinPortInput_;
            }

            if (target) {
                for (const char* p = event.text.text; *p != '\0'; ++p) {
                    const char ch = *p;
                    if (activeInput_ == InputField::JoinIp) {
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
            player_.pitch = std::clamp(player_.pitch, -1.2f, 1.2f);
        }
    }

    if (scene_ != Scene::InGame) {
        int mx = 0;
        int my = 0;
        const Uint32 mask = SDL_GetMouseState(&mx, &my);
        const bool leftDown = (mask & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
        if (leftDown && !leftMouseWasDown_) {
            int w = 1;
            int h = 1;
            SDL_GetWindowSize(window_, &w, &h);

            if (scene_ == Scene::MainMenu) {
                Button play{w * 0.5f - 120.0f, h * 0.5f - 30.0f, 240.0f, 46.0f, "PLAY"};
                Button quit{w * 0.5f - 120.0f, h * 0.5f + 28.0f, 240.0f, 46.0f, "QUIT"};
                Button settings{w * 0.5f - 120.0f, h * 0.5f + 86.0f, 240.0f, 46.0f, "SETTINGS"};
                if (isPointInButton(mx, my, play)) {
                    scene_ = Scene::PlayMenu;
                } else if (isPointInButton(mx, my, quit)) {
                    running_ = false;
                } else if (isPointInButton(mx, my, settings)) {
                    scene_ = Scene::SettingsMenu;
                }
            } else if (scene_ == Scene::PlayMenu) {
                Button single{w * 0.5f - 140.0f, h * 0.5f - 62.0f, 280.0f, 42.0f, "SINGLE PLAYER"};
                Button host{w * 0.5f - 140.0f, h * 0.5f - 10.0f, 280.0f, 42.0f, "HOST"};
                Button join{w * 0.5f - 140.0f, h * 0.5f + 42.0f, 280.0f, 42.0f, "JOIN"};
                Button back{w * 0.5f - 140.0f, h * 0.5f + 94.0f, 280.0f, 42.0f, "BACK"};

                if (isPointInButton(mx, my, single)) {
                    startGame(PlayMode::SinglePlayer);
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
                Button minus{w * 0.5f - 140.0f, h * 0.5f - 10.0f, 64.0f, 42.0f, "-"};
                Button plus{w * 0.5f + 76.0f, h * 0.5f - 10.0f, 64.0f, 42.0f, "+"};
                Button back{w * 0.5f - 140.0f, h * 0.5f + 58.0f, 280.0f, 42.0f, "BACK"};
                if (isPointInButton(mx, my, minus)) {
                    renderDistanceChunks_ = std::max(1, renderDistanceChunks_ - 1);
                    applyRenderDistanceSetting();
                } else if (isPointInButton(mx, my, plus)) {
                    renderDistanceChunks_ = std::min(24, renderDistanceChunks_ + 1);
                    applyRenderDistanceSetting();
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
    const bool crouchHeld = keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_C];
    if (crouchHeld) {
        isCrouching_ = true;
    } else if (isCrouching_ && hasStandingRoom(player_.position)) {
        isCrouching_ = false;
    }

    const float moveSpeed = isCrouching_ ? kCrouchMoveSpeed : kMoveSpeed;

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

    const float playerHeight = currentPlayerHeight();
    const bool hasHeadroomToJump = hasJumpHeadroom(player_.position, playerHeight);
    if (keys[SDL_SCANCODE_SPACE] && isGrounded_ && hasHeadroomToJump) {
        verticalVelocity_ = kJumpSpeed;
        isGrounded_ = false;
    }

    const float speedSq = moveDir.x * moveDir.x + moveDir.z * moveDir.z;
    if (speedSq > 0.0001f) {
        const Vec3 velocity = normalize(moveDir) * (moveSpeed * dt);

        Vec3 tryX = player_.position;
        tryX.x += velocity.x;
        if (!collidesAt(tryX, playerHeight)) {
            player_.position.x = tryX.x;
        } else {
            Vec3 stepX = tryX;
            stepX.y += kStepHeight;
            if (!collidesAt(stepX, playerHeight)) {
                player_.position = stepX;
                verticalVelocity_ = 0.0f;
                isGrounded_ = true;
            }
        }

        Vec3 tryZ = player_.position;
        tryZ.z += velocity.z;
        if (!collidesAt(tryZ, playerHeight)) {
            player_.position.z = tryZ.z;
        } else {
            Vec3 stepZ = tryZ;
            stepZ.y += kStepHeight;
            if (!collidesAt(stepZ, playerHeight)) {
                player_.position = stepZ;
                verticalVelocity_ = 0.0f;
                isGrounded_ = true;
            }
        }

        if (!collidesAt(player_.position, playerHeight)) {
            lastSafePosition_ = player_.position;
            hasLastSafePosition_ = true;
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

    if (scene_ != Scene::InGame) {
        return;
    }

    world_.updateStreaming(player_.position, kBlockSize, player_.yaw);
    syncMultiplayer();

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

    const float minY = kBlockSize * 0.5f;
    const float maxY = std::max(minY, static_cast<float>(world_.height()) * kBlockSize - playerHeight);
    player_.position.y = std::clamp(player_.position.y, minY, maxY);

    if (!collidesAt(player_.position, playerHeight)) {
        lastSafePosition_ = player_.position;
        hasLastSafePosition_ = true;
    } else if (hasLastSafePosition_) {
        player_.position = lastSafePosition_;
        verticalVelocity_ = 0.0f;
        isGrounded_ = true;
    } else {
        player_.position = findSpawnPosition();
        lastSafePosition_ = player_.position;
        hasLastSafePosition_ = true;
        verticalVelocity_ = 0.0f;
        isGrounded_ = false;
    }
}

void Game::render() {
    int w = 1;
    int h = 1;
    SDL_GetWindowSize(window_, &w, &h);

    if (scene_ == Scene::InGame) {
        Player camera = player_;
        camera.position.y += currentEyeHeight();
        renderer_.syncAndRender(world_, camera, w, h);
        renderRemotePlayer(camera, w, h);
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
    lastRemoteUpdateTicks_ = 0;
    lastSafePosition_ = player_.position;
    hasLastSafePosition_ = true;

    scene_ = Scene::InGame;
    setMouseCaptured(true);
}

void Game::applyRenderDistanceSetting() {
    world_.setLoadRadiusChunks(renderDistanceChunks_);
    const float distance = static_cast<float>(world_.chunkSize() * renderDistanceChunks_) * kBlockSize * 1.2f;
    renderer_.setRenderDistance(distance);
    renderer_.setGpuChunkRendering(false);
}

void Game::setMouseCaptured(bool captured) {
    SDL_SetRelativeMouseMode(captured ? SDL_TRUE : SDL_FALSE);
    SDL_ShowCursor(captured ? SDL_DISABLE : SDL_ENABLE);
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

    begin2D(w, h);
    drawText2D(w * 0.5f - 80.0f, h * 0.28f, "HYXEL", 5.0f, 0.92f, 0.95f, 1.0f);
    renderButton(play, isButtonHovered(play));
    renderButton(quit, isButtonHovered(quit));
    renderButton(settings, isButtonHovered(settings));
    end2D();
}

void Game::renderPlayMenu(int w, int h) {
    Button single{w * 0.5f - 140.0f, h * 0.5f - 62.0f, 280.0f, 42.0f, "SINGLE PLAYER"};
    Button host{w * 0.5f - 140.0f, h * 0.5f - 10.0f, 280.0f, 42.0f, "HOST"};
    Button join{w * 0.5f - 140.0f, h * 0.5f + 42.0f, 280.0f, 42.0f, "JOIN"};
    Button back{w * 0.5f - 140.0f, h * 0.5f + 94.0f, 280.0f, 42.0f, "BACK"};

    begin2D(w, h);
    drawText2D(w * 0.5f - 140.0f, h * 0.24f, "PLAY MODE", 3.0f, 0.92f, 0.95f, 1.0f);
    renderButton(single, isButtonHovered(single));
    renderButton(host, isButtonHovered(host));
    renderButton(join, isButtonHovered(join));
    renderButton(back, isButtonHovered(back));
    end2D();
}

void Game::renderSettingsMenu(int w, int h) {
    Button minus{w * 0.5f - 140.0f, h * 0.5f - 10.0f, 64.0f, 42.0f, "-"};
    Button plus{w * 0.5f + 76.0f, h * 0.5f - 10.0f, 64.0f, 42.0f, "+"};
    Button back{w * 0.5f - 140.0f, h * 0.5f + 58.0f, 280.0f, 42.0f, "BACK"};

    char rdText[64];
    std::snprintf(rdText, sizeof(rdText), "RENDER DISTANCE: %d", renderDistanceChunks_);

    begin2D(w, h);
    drawText2D(w * 0.5f - 160.0f, h * 0.28f, "SETTINGS", 4.0f, 0.92f, 0.95f, 1.0f);
    drawText2D(w * 0.5f - 150.0f, h * 0.5f - 62.0f, rdText, 2.2f, 0.90f, 0.94f, 1.0f);
    renderButton(minus, isButtonHovered(minus));
    renderButton(plus, isButtonHovered(plus));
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

    const int len = static_cast<int>(std::strlen(fpsText));
    const float fpsScale = 2.0f;
    const float textWidth = ((static_cast<float>(len) * 6.0f) - 1.0f) * fpsScale;

    begin2D(w, h);
    const float fpsX = std::max(6.0f, static_cast<float>(w) - textWidth - 10.0f);
    drawText2D(fpsX, 10.0f, fpsText, fpsScale, 0.94f, 0.96f, 1.0f);
    if (scene_ == Scene::InGame) {
        drawText2D(12.0f, 10.0f, modeLabel(), 2.0f, 0.88f, 0.92f, 0.98f);
    }
    end2D();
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

    const float r = kPlayerRadius;
    const float y0 = remotePlayer_.position.y;
    const float y1 = remotePlayer_.position.y + kStandHeight;
    const float x0 = remotePlayer_.position.x - r;
    const float x1 = remotePlayer_.position.x + r;
    const float z0 = remotePlayer_.position.z - r;
    const float z1 = remotePlayer_.position.z + r;

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glColor3f(0.95f, 0.20f, 0.20f);
    glBegin(GL_QUADS);
    glVertex3f(x0, y0, z1); glVertex3f(x1, y0, z1); glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1); // front
    glVertex3f(x1, y0, z0); glVertex3f(x0, y0, z0); glVertex3f(x0, y1, z0); glVertex3f(x1, y1, z0); // back
    glVertex3f(x0, y0, z0); glVertex3f(x0, y0, z1); glVertex3f(x0, y1, z1); glVertex3f(x0, y1, z0); // left
    glVertex3f(x1, y0, z1); glVertex3f(x1, y0, z0); glVertex3f(x1, y1, z0); glVertex3f(x1, y1, z1); // right
    glVertex3f(x0, y1, z0); glVertex3f(x0, y1, z1); glVertex3f(x1, y1, z1); glVertex3f(x1, y1, z0); // top
    glVertex3f(x0, y0, z1); glVertex3f(x0, y0, z0); glVertex3f(x1, y0, z0); glVertex3f(x1, y0, z1); // bottom
    glEnd();
}

void Game::syncMultiplayer() {
    if (mode_ == PlayMode::SinglePlayer) {
        return;
    }

    network_.poll();
    if (!network_.isConnected()) {
        if (SDL_GetTicks() - lastRemoteUpdateTicks_ > 2000) {
            remoteVisible_ = false;
        }
        return;
    }

    NetPlayerPacket out{
        player_.position.x,
        player_.position.y,
        player_.position.z,
        player_.yaw,
        player_.pitch,
    };
    (void)network_.sendData(&out, sizeof(out));

    for (;;) {
        NetPlayerPacket in{};
        const int rc = network_.recvData(&in, sizeof(in));
        if (rc <= 0) {
            break;
        }
        if (rc == static_cast<int>(sizeof(in))) {
            remotePlayer_.position = {in.x, in.y, in.z};
            remotePlayer_.yaw = in.yaw;
            remotePlayer_.pitch = in.pitch;
            remoteVisible_ = true;
            lastRemoteUpdateTicks_ = SDL_GetTicks();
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
    const float probeY = feetPos.y - (kBlockSize * 0.35f);
    const float sampleRadius = std::max(0.0f, kPlayerRadius - (kBlockSize * 0.30f));
    const std::array<Vec3, 5> samples{
        Vec3{feetPos.x, probeY, feetPos.z},
        Vec3{feetPos.x - sampleRadius, probeY, feetPos.z - sampleRadius},
        Vec3{feetPos.x + sampleRadius, probeY, feetPos.z - sampleRadius},
        Vec3{feetPos.x - sampleRadius, probeY, feetPos.z + sampleRadius},
        Vec3{feetPos.x + sampleRadius, probeY, feetPos.z + sampleRadius},
    };

    for (const Vec3& sample : samples) {
        if (isSolidAtWorld(sample)) {
            return true;
        }
    }
    return false;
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
