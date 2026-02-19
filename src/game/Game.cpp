#include "hyxel/game/Game.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>

namespace hyxel {

namespace {

constexpr int kLogicalWidth = 320;
constexpr int kLogicalHeight = 180;
constexpr float kBlockSize = 0.08f;
constexpr float kPlayerRadius = 0.18f;
constexpr float kStandHeight = 1.45f;
constexpr float kCrouchHeight = 0.95f;
constexpr float kStandEyeHeight = 1.30f;
constexpr float kCrouchEyeHeight = 0.80f;
constexpr float kMoveSpeed = 3.8f;
constexpr float kCrouchMoveSpeed = 2.2f;
constexpr float kJumpSpeed = 5.4f;
constexpr float kGravity = 16.5f;
constexpr float kMaxFallSpeed = 19.0f;
constexpr float kStepHeight = 0.42f;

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
        case '.': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x06};
        case '-': return {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00};
        case ' ': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        default: return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    }
}

} // namespace

Game::Game() : world_(64, 48, 64) {}

Game::~Game() {
    cleanup();
}

bool Game::initialize() {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }

    window_ = SDL_CreateWindow("Hyxel", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 960, 540, SDL_WINDOW_SHOWN);
    if (!window_) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        cleanup();
        return false;
    }

    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer_) {
        SDL_Log("SDL_CreateRenderer failed: %s", SDL_GetError());
        cleanup();
        return false;
    }

    SDL_RenderSetLogicalSize(renderer_, kLogicalWidth, kLogicalHeight);

    world_.generateTerrain();
    softwareRenderer_ = std::make_unique<SoftwareRenderer>(renderer_, kLogicalWidth, kLogicalHeight, kBlockSize);

    hostStatus_ = "OFFLINE";
    joinStatus_ = "OFFLINE";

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
        }

        if (scene_ == Scene::InGame) {
            leftMouseWasDown_ = false;
            if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE) {
                network_.disconnect();
                hostStatus_ = "OFFLINE";
                joinStatus_ = "OFFLINE";
                scene_ = Scene::MainMenu;
                setMouseCaptured(false);
                setTextInputActive(false);
                continue;
            }
            if (event.type == SDL_MOUSEMOTION) {
                player_.yaw -= static_cast<float>(event.motion.xrel) * 0.0025f;
                player_.pitch -= static_cast<float>(event.motion.yrel) * 0.0020f;
                player_.pitch = std::clamp(player_.pitch, -1.2f, 1.2f);
            }
        } else {
            if (event.type == SDL_KEYDOWN) {
                processMenuKey(event);
            }
            if (event.type == SDL_TEXTINPUT) {
                processMenuText(event);
            }

        }
    }

    if (scene_ != Scene::InGame) {
        int mouseWindowX = 0;
        int mouseWindowY = 0;
        const Uint32 mouseMask = SDL_GetMouseState(&mouseWindowX, &mouseWindowY);
        const bool leftMouseDown = (mouseMask & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
        if (leftMouseDown && !leftMouseWasDown_) {
            processMenuInput(mouseWindowX, mouseWindowY);
        }
        leftMouseWasDown_ = leftMouseDown;
    }

    if (scene_ == Scene::InGame) {
        processGameInput(dt);
    }
}

void Game::processGameInput(float dt) {
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    const bool crouchHeld = keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_C];
    if (crouchHeld) {
        isCrouching_ = true;
    } else if (isCrouching_ && hasStandingRoom(player_.position)) {
        isCrouching_ = false;
    }

    const float moveSpeed = isCrouching_ ? kCrouchMoveSpeed : kMoveSpeed;

    const Vec3 forward = {std::sin(player_.yaw), 0.0f, std::cos(player_.yaw)};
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

    const bool jumpDown = keys[SDL_SCANCODE_SPACE];
    if (jumpDown && isGrounded_) {
        verticalVelocity_ = kJumpSpeed;
        isGrounded_ = false;
    }

    const float speedSq = moveDir.x * moveDir.x + moveDir.z * moveDir.z;
    if (speedSq > 0.0001f) {
        const Vec3 velocity = normalize(moveDir) * (moveSpeed * dt);
        const float playerHeight = currentPlayerHeight();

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
    }
}

void Game::processMenuInput(int windowX, int windowY) {
    if (scene_ == Scene::MainMenu) {
        const Button play{{kLogicalWidth / 2 - 58, 78, 116, 22}, "PLAY"};
        const Button quit{{kLogicalWidth / 2 - 58, 106, 116, 22}, "QUIT"};

        if (windowPointInLogicalRect(windowX, windowY, play.rect)) {
            scene_ = Scene::PlayMenu;
        } else if (windowPointInLogicalRect(windowX, windowY, quit.rect)) {
            running_ = false;
        }
        return;
    }

    if (scene_ == Scene::PlayMenu) {
        const Button single{{kLogicalWidth / 2 - 66, 56, 132, 20}, "SINGLE PLAYER"};
        const Button host{{kLogicalWidth / 2 - 66, 82, 132, 20}, "HOST"};
        const Button join{{kLogicalWidth / 2 - 66, 108, 132, 20}, "JOIN"};
        const Button back{{kLogicalWidth / 2 - 66, 134, 132, 20}, "BACK"};

        if (windowPointInLogicalRect(windowX, windowY, single.rect)) {
            startGame(PlayMode::SinglePlayer);
        } else if (windowPointInLogicalRect(windowX, windowY, host.rect)) {
            scene_ = Scene::HostMenu;
            activeInput_ = InputField::HostPort;
            hostStatus_ = "OFFLINE";
            setTextInputActive(true);
        } else if (windowPointInLogicalRect(windowX, windowY, join.rect)) {
            scene_ = Scene::JoinMenu;
            activeInput_ = InputField::JoinIp;
            joinStatus_ = "OFFLINE";
            setTextInputActive(true);
        } else if (windowPointInLogicalRect(windowX, windowY, back.rect)) {
            scene_ = Scene::MainMenu;
        }
        return;
    }

    if (scene_ == Scene::HostMenu) {
        const SDL_Rect portRect{kLogicalWidth / 2 - 64, 58, 128, 18};
        const Button startHost{{kLogicalWidth / 2 - 66, 88, 132, 20}, "START HOST"};
        const Button startGameBtn{{kLogicalWidth / 2 - 66, 114, 132, 20}, "START GAME"};
        const Button back{{kLogicalWidth / 2 - 66, 140, 132, 20}, "BACK"};

        if (windowPointInLogicalRect(windowX, windowY, portRect)) {
            activeInput_ = InputField::HostPort;
        } else if (windowPointInLogicalRect(windowX, windowY, startHost.rect)) {
            const uint16_t port = parsePortOrDefault(hostPortInput_, 25565);
            if (network_.startHost(port)) {
                hostStatus_ = network_.status();
            } else {
                hostStatus_ = network_.status();
            }
        } else if (windowPointInLogicalRect(windowX, windowY, startGameBtn.rect)) {
            startGame(PlayMode::Host);
        } else if (windowPointInLogicalRect(windowX, windowY, back.rect)) {
            network_.disconnect();
            hostStatus_ = "OFFLINE";
            scene_ = Scene::PlayMenu;
            activeInput_ = InputField::None;
            setTextInputActive(false);
        }
        return;
    }

    if (scene_ == Scene::JoinMenu) {
        const SDL_Rect ipRect{kLogicalWidth / 2 - 64, 52, 128, 18};
        const SDL_Rect portRect{kLogicalWidth / 2 - 64, 80, 128, 18};
        const Button connect{{kLogicalWidth / 2 - 66, 110, 132, 20}, "CONNECT"};
        const Button back{{kLogicalWidth / 2 - 66, 136, 132, 20}, "BACK"};

        if (windowPointInLogicalRect(windowX, windowY, ipRect)) {
            activeInput_ = InputField::JoinIp;
        } else if (windowPointInLogicalRect(windowX, windowY, portRect)) {
            activeInput_ = InputField::JoinPort;
        } else if (windowPointInLogicalRect(windowX, windowY, connect.rect)) {
            const uint16_t port = parsePortOrDefault(joinPortInput_, 25565);
            if (network_.startJoin(joinIpInput_, port)) {
                joinStatus_ = network_.status();
                if (network_.isConnected()) {
                    startGame(PlayMode::Join);
                }
            } else {
                joinStatus_ = network_.status();
            }
        } else if (windowPointInLogicalRect(windowX, windowY, back.rect)) {
            network_.disconnect();
            joinStatus_ = "OFFLINE";
            scene_ = Scene::PlayMenu;
            activeInput_ = InputField::None;
            setTextInputActive(false);
        }
    }
}

void Game::processMenuKey(const SDL_Event& event) {
    if (scene_ == Scene::MainMenu) {
        if (event.key.keysym.sym == SDLK_1 || event.key.keysym.sym == SDLK_RETURN || event.key.keysym.sym == SDLK_KP_ENTER) {
            scene_ = Scene::PlayMenu;
            return;
        }
        if (event.key.keysym.sym == SDLK_2 || event.key.keysym.sym == SDLK_q) {
            running_ = false;
            return;
        }
    } else if (scene_ == Scene::PlayMenu) {
        if (event.key.keysym.sym == SDLK_1) {
            startGame(PlayMode::SinglePlayer);
            return;
        }
        if (event.key.keysym.sym == SDLK_2) {
            scene_ = Scene::HostMenu;
            activeInput_ = InputField::HostPort;
            hostStatus_ = "OFFLINE";
            setTextInputActive(true);
            return;
        }
        if (event.key.keysym.sym == SDLK_3) {
            scene_ = Scene::JoinMenu;
            activeInput_ = InputField::JoinIp;
            joinStatus_ = "OFFLINE";
            setTextInputActive(true);
            return;
        }
        if (event.key.keysym.sym == SDLK_4) {
            scene_ = Scene::MainMenu;
            return;
        }
    }

    if (event.key.keysym.sym == SDLK_ESCAPE) {
        if (scene_ == Scene::PlayMenu) {
            scene_ = Scene::MainMenu;
            setTextInputActive(false);
            activeInput_ = InputField::None;
        } else if (scene_ == Scene::HostMenu || scene_ == Scene::JoinMenu) {
            network_.disconnect();
            hostStatus_ = "OFFLINE";
            joinStatus_ = "OFFLINE";
            scene_ = Scene::PlayMenu;
            setTextInputActive(false);
            activeInput_ = InputField::None;
        }
        return;
    }

    if (event.key.keysym.sym == SDLK_BACKSPACE) {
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
        return;
    }

    if (event.key.keysym.sym == SDLK_TAB && scene_ == Scene::JoinMenu) {
        if (activeInput_ == InputField::JoinIp) {
            activeInput_ = InputField::JoinPort;
        } else {
            activeInput_ = InputField::JoinIp;
        }
        return;
    }

    if (event.key.keysym.sym == SDLK_RETURN || event.key.keysym.sym == SDLK_KP_ENTER) {
        if (scene_ == Scene::HostMenu) {
            const uint16_t port = parsePortOrDefault(hostPortInput_, 25565);
            network_.startHost(port);
            hostStatus_ = network_.status();
        } else if (scene_ == Scene::JoinMenu) {
            const uint16_t port = parsePortOrDefault(joinPortInput_, 25565);
            network_.startJoin(joinIpInput_, port);
            joinStatus_ = network_.status();
            if (network_.isConnected()) {
                startGame(PlayMode::Join);
            }
        }
    }
}

void Game::processMenuText(const SDL_Event& event) {
    std::string* target = nullptr;
    if (activeInput_ == InputField::HostPort) {
        target = &hostPortInput_;
    } else if (activeInput_ == InputField::JoinIp) {
        target = &joinIpInput_;
    } else if (activeInput_ == InputField::JoinPort) {
        target = &joinPortInput_;
    }

    if (!target) {
        return;
    }

    for (const char* p = event.text.text; *p != '\0'; ++p) {
        const char ch = *p;
        if (activeInput_ == InputField::JoinIp) {
            if (((ch >= '0' && ch <= '9') || ch == '.') && target->size() < 15) {
                target->push_back(ch);
            }
        } else {
            if (ch >= '0' && ch <= '9' && target->size() < 5) {
                target->push_back(ch);
            }
        }
    }
}

void Game::startGame(PlayMode mode) {
    mode_ = mode;
    player_ = Player{};
    player_.position = findSpawnPosition();
    lastSafePosition_ = player_.position;
    hasLastSafePosition_ = true;
    verticalVelocity_ = 0.0f;
    isGrounded_ = false;
    isCrouching_ = false;
    world_.generateTerrain();
    scene_ = Scene::InGame;
    activeInput_ = InputField::None;
    setTextInputActive(false);
    setMouseCaptured(true);
}

void Game::update(float dt) {
    (void)dt;

    network_.poll();
    if (scene_ == Scene::HostMenu) {
        hostStatus_ = network_.status();
    } else if (scene_ == Scene::JoinMenu) {
        joinStatus_ = network_.status();
        if (network_.isConnected()) {
            startGame(PlayMode::Join);
        }
    }

    if (scene_ != Scene::InGame) {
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
        const float direction = verticalVelocity_ > 0.0f ? 1.0f : -1.0f;
        float lo = player_.position.y;
        float hi = target.y;
        for (int i = 0; i < 8; ++i) {
            const float mid = 0.5f * (lo + hi);
            Vec3 probe = player_.position;
            probe.y = mid;
            if (collidesAt(probe, playerHeight)) {
                if (direction > 0.0f) {
                    hi = mid;
                } else {
                    lo = mid;
                }
            } else {
                if (direction > 0.0f) {
                    lo = mid;
                } else {
                    hi = mid;
                }
            }
        }
        player_.position.y = (direction > 0.0f) ? lo : hi;
        if (verticalVelocity_ < 0.0f) {
            isGrounded_ = true;
        }
        verticalVelocity_ = 0.0f;
    }

    Vec3 groundProbe = player_.position;
    groundProbe.y -= (kBlockSize * 0.3f);
    if (collidesAt(groundProbe, playerHeight)) {
        isGrounded_ = true;
    }

    const float minX = kPlayerRadius;
    const float minY = 0.05f;
    const float minZ = kPlayerRadius;
    const float maxX = std::max(minX, static_cast<float>(world_.width()) * kBlockSize - kPlayerRadius);
    const float maxY = std::max(minY, static_cast<float>(world_.height()) * kBlockSize - playerHeight);
    const float maxZ = std::max(minZ, static_cast<float>(world_.depth()) * kBlockSize - kPlayerRadius);
    player_.position.x = std::clamp(player_.position.x, minX, maxX);
    player_.position.y = std::clamp(player_.position.y, minY, maxY);
    player_.position.z = std::clamp(player_.position.z, minZ, maxZ);

    if (!collidesAt(player_.position, playerHeight)) {
        lastSafePosition_ = player_.position;
        hasLastSafePosition_ = true;
    }

    if (collidesAt(player_.position, playerHeight)) {
        bool resolved = false;

        // Try to resolve tiny overlaps locally before falling back to respawn.
        for (int i = 0; i < 12; ++i) {
            Vec3 candidate = player_.position;
            candidate.y += (kBlockSize * 0.35f);
            if (!collidesAt(candidate, playerHeight)) {
                player_.position = candidate;
                verticalVelocity_ = 0.0f;
                isGrounded_ = true;
                resolved = true;
                break;
            }
        }

        if (!resolved) {
            const float step = kBlockSize * 0.4f;
            const std::array<Vec3, 8> offsets = {
                Vec3{ step, 0.0f, 0.0f}, Vec3{-step, 0.0f, 0.0f},
                Vec3{0.0f, 0.0f,  step}, Vec3{0.0f, 0.0f, -step},
                Vec3{ step, 0.0f,  step}, Vec3{-step, 0.0f,  step},
                Vec3{ step, 0.0f, -step}, Vec3{-step, 0.0f, -step},
            };
            for (const Vec3& offset : offsets) {
                Vec3 candidate = player_.position + offset;
                if (!collidesAt(candidate, playerHeight)) {
                    player_.position = candidate;
                    verticalVelocity_ = 0.0f;
                    resolved = true;
                    break;
                }
            }
        }

        if (!resolved) {
            if (hasLastSafePosition_) {
                player_.position = lastSafePosition_;
                verticalVelocity_ = 0.0f;
                isGrounded_ = false;
            } else {
                player_.position = findSpawnPosition();
                lastSafePosition_ = player_.position;
                hasLastSafePosition_ = true;
                verticalVelocity_ = 0.0f;
                isGrounded_ = false;
            }
        }
    } else {
        lastSafePosition_ = player_.position;
        hasLastSafePosition_ = true;
    }
}

void Game::render() {
    if (scene_ == Scene::MainMenu) {
        renderMainMenu();
    } else if (scene_ == Scene::PlayMenu) {
        renderPlayMenu();
    } else if (scene_ == Scene::HostMenu) {
        renderHostMenu();
    } else if (scene_ == Scene::JoinMenu) {
        renderJoinMenu();
    } else {
        renderGame();
    }

    SDL_RenderPresent(renderer_);
}

void Game::renderMainMenu() {
    SDL_SetRenderDrawColor(renderer_, 11, 14, 24, 255);
    SDL_RenderClear(renderer_);

    drawText(118, 36, "HYXEL", {230, 236, 248, 255}, 3);

    const Button play{{kLogicalWidth / 2 - 58, 78, 116, 22}, "PLAY"};
    const Button quit{{kLogicalWidth / 2 - 58, 106, 116, 22}, "QUIT"};

    renderButton(play, isButtonHovered(play));
    renderButton(quit, isButtonHovered(quit));
}

void Game::renderPlayMenu() {
    SDL_SetRenderDrawColor(renderer_, 10, 18, 28, 255);
    SDL_RenderClear(renderer_);

    drawText(111, 24, "PLAY MODE", {230, 236, 248, 255}, 2);

    const Button single{{kLogicalWidth / 2 - 66, 56, 132, 20}, "SINGLE PLAYER"};
    const Button host{{kLogicalWidth / 2 - 66, 82, 132, 20}, "HOST"};
    const Button join{{kLogicalWidth / 2 - 66, 108, 132, 20}, "JOIN"};
    const Button back{{kLogicalWidth / 2 - 66, 134, 132, 20}, "BACK"};

    renderButton(single, isButtonHovered(single));
    renderButton(host, isButtonHovered(host));
    renderButton(join, isButtonHovered(join));
    renderButton(back, isButtonHovered(back));
}

void Game::renderHostMenu() {
    SDL_SetRenderDrawColor(renderer_, 12, 20, 30, 255);
    SDL_RenderClear(renderer_);

    drawText(122, 20, "HOST", {230, 236, 248, 255}, 2);

    const SDL_Rect portRect{kLogicalWidth / 2 - 64, 58, 128, 18};
    renderInputBox(portRect, "PORT", hostPortInput_, activeInput_ == InputField::HostPort);

    const Button startHost{{kLogicalWidth / 2 - 66, 88, 132, 20}, "START HOST"};
    const Button startGameBtn{{kLogicalWidth / 2 - 66, 114, 132, 20}, "START GAME"};
    const Button back{{kLogicalWidth / 2 - 66, 140, 132, 20}, "BACK"};

    renderButton(startHost, isButtonHovered(startHost));
    renderButton(startGameBtn, isButtonHovered(startGameBtn));
    renderButton(back, isButtonHovered(back));

    drawText(56, 38, "STATUS", {180, 196, 214, 255}, 1);
    drawText(56, 44, hostStatus_.c_str(), {226, 236, 245, 255}, 1);
}

void Game::renderJoinMenu() {
    SDL_SetRenderDrawColor(renderer_, 13, 20, 33, 255);
    SDL_RenderClear(renderer_);

    drawText(124, 20, "JOIN", {230, 236, 248, 255}, 2);

    const SDL_Rect ipRect{kLogicalWidth / 2 - 64, 52, 128, 18};
    const SDL_Rect portRect{kLogicalWidth / 2 - 64, 80, 128, 18};
    renderInputBox(ipRect, "IP", joinIpInput_, activeInput_ == InputField::JoinIp);
    renderInputBox(portRect, "PORT", joinPortInput_, activeInput_ == InputField::JoinPort);

    const Button connect{{kLogicalWidth / 2 - 66, 110, 132, 20}, "CONNECT"};
    const Button back{{kLogicalWidth / 2 - 66, 136, 132, 20}, "BACK"};

    renderButton(connect, isButtonHovered(connect));
    renderButton(back, isButtonHovered(back));

    drawText(56, 38, "STATUS", {180, 196, 214, 255}, 1);
    drawText(56, 44, joinStatus_.c_str(), {226, 236, 245, 255}, 1);
}

void Game::renderGame() {
    SDL_SetRenderDrawColor(renderer_, 8, 12, 22, 255);
    SDL_RenderClear(renderer_);

    Player cameraPlayer = player_;
    cameraPlayer.position.y += currentEyeHeight();
    softwareRenderer_->render(world_, cameraPlayer);

    SDL_Rect crosshairH{kLogicalWidth / 2 - 3, kLogicalHeight / 2, 7, 1};
    SDL_Rect crosshairV{kLogicalWidth / 2, kLogicalHeight / 2 - 3, 1, 7};
    SDL_SetRenderDrawColor(renderer_, 240, 240, 240, 220);
    SDL_RenderFillRect(renderer_, &crosshairH);
    SDL_RenderFillRect(renderer_, &crosshairV);

    drawText(5, 5, modeLabel(), {235, 240, 245, 255}, 1);
    drawText(5, 12, isCrouching_ ? "STANCE: CROUCH" : "STANCE: STAND", {210, 224, 236, 255}, 1);
    drawText(5, 19, isGrounded_ ? "GROUND: YES" : "GROUND: NO", {210, 224, 236, 255}, 1);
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

uint16_t Game::parsePortOrDefault(const std::string& text, uint16_t fallback) const {
    if (text.empty()) {
        return fallback;
    }

    int value = 0;
    for (char ch : text) {
        if (ch < '0' || ch > '9') {
            return fallback;
        }
        value = value * 10 + (ch - '0');
        if (value > 65535) {
            return fallback;
        }
    }
    if (value <= 0) {
        return fallback;
    }
    return static_cast<uint16_t>(value);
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

bool Game::hasStandingRoom(const Vec3& feetPos) const {
    return !collidesAt(feetPos, kStandHeight);
}

Vec3 Game::findSpawnPosition() const {
    const float centerX = static_cast<float>(world_.width()) * kBlockSize * 0.5f;
    const float centerZ = static_cast<float>(world_.depth()) * kBlockSize * 0.5f;
    const float topY = static_cast<float>(world_.height()) * kBlockSize - kStandHeight - 0.1f;
    const float bottomY = 0.1f;

    for (int ring = 0; ring <= 6; ++ring) {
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

bool Game::windowPointInLogicalRect(int windowX, int windowY, const SDL_Rect& logicalRect) const {
    int windowW = 0;
    int windowH = 0;
    SDL_GetWindowSize(window_, &windowW, &windowH);
    if (windowW <= 0 || windowH <= 0) {
        return false;
    }

    const float scaleX = static_cast<float>(windowW) / static_cast<float>(kLogicalWidth);
    const float scaleY = static_cast<float>(windowH) / static_cast<float>(kLogicalHeight);
    const float scale = std::min(scaleX, scaleY);
    if (scale <= 0.0f) {
        return false;
    }

    const SDL_Rect windowRect{
        static_cast<int>((static_cast<float>(logicalRect.x) * scale) + (static_cast<float>(windowW) - (static_cast<float>(kLogicalWidth) * scale)) * 0.5f),
        static_cast<int>((static_cast<float>(logicalRect.y) * scale) + (static_cast<float>(windowH) - (static_cast<float>(kLogicalHeight) * scale)) * 0.5f),
        static_cast<int>(static_cast<float>(logicalRect.w) * scale),
        static_cast<int>(static_cast<float>(logicalRect.h) * scale),
    };

    return pointInRect(windowX, windowY, windowRect);
}

bool Game::isButtonHovered(const Button& button) const {
    int mouseWindowX = 0;
    int mouseWindowY = 0;
    SDL_GetMouseState(&mouseWindowX, &mouseWindowY);
    return windowPointInLogicalRect(mouseWindowX, mouseWindowY, button.rect);
}

bool Game::pointInRect(int x, int y, const SDL_Rect& rect) const {
    return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;
}

void Game::renderButton(const Button& button, bool hovered) const {
    const SDL_Color bg = hovered ? SDL_Color{80, 122, 180, 255} : SDL_Color{36, 58, 94, 255};
    const SDL_Color border = hovered ? SDL_Color{172, 208, 255, 255} : SDL_Color{108, 144, 198, 255};

    SDL_SetRenderDrawColor(renderer_, bg.r, bg.g, bg.b, bg.a);
    SDL_RenderFillRect(renderer_, &button.rect);

    SDL_SetRenderDrawColor(renderer_, border.r, border.g, border.b, border.a);
    SDL_RenderDrawRect(renderer_, &button.rect);

    int textScale = 2;
    int textWidth = 0;
    for (const char* p = button.label; *p != '\0'; ++p) {
        textWidth += 6 * textScale;
    }
    textWidth -= textScale;

    const int textHeight = 7 * textScale;
    const int tx = button.rect.x + (button.rect.w - textWidth) / 2;
    const int ty = button.rect.y + (button.rect.h - textHeight) / 2;
    drawText(tx, ty, button.label, {242, 246, 252, 255}, textScale);
}

void Game::renderInputBox(const SDL_Rect& rect, const char* label, const std::string& value, bool active) const {
    const SDL_Color bg = active ? SDL_Color{28, 50, 84, 255} : SDL_Color{20, 36, 62, 255};
    const SDL_Color border = active ? SDL_Color{165, 206, 255, 255} : SDL_Color{100, 132, 175, 255};

    SDL_SetRenderDrawColor(renderer_, bg.r, bg.g, bg.b, bg.a);
    SDL_RenderFillRect(renderer_, &rect);

    SDL_SetRenderDrawColor(renderer_, border.r, border.g, border.b, border.a);
    SDL_RenderDrawRect(renderer_, &rect);

    drawText(rect.x - 24, rect.y + 6, label, {190, 208, 226, 255}, 1);
    drawText(rect.x + 4, rect.y + 5, value.c_str(), {236, 244, 252, 255}, 1);
}

void Game::drawText(int x, int y, const char* text, SDL_Color color, int scale) const {
    SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, color.a);

    int cursorX = x;
    for (const char* p = text; *p != '\0'; ++p) {
        const auto glyph = glyphFor(*p);

        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if ((glyph[row] >> (4 - col)) & 1) {
                    SDL_Rect pixel{cursorX + col * scale, y + row * scale, scale, scale};
                    SDL_RenderFillRect(renderer_, &pixel);
                }
            }
        }

        cursorX += 6 * scale;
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

void Game::cleanup() {
    network_.disconnect();
    softwareRenderer_.reset();
    if (renderer_) {
        SDL_DestroyRenderer(renderer_);
        renderer_ = nullptr;
    }
    if (window_) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
    SDL_Quit();
}

} // namespace hyxel
