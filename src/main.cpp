#include "hyxel/game/Game.hpp"

int main() {
    hyxel::Game game;
    if (!game.initialize()) {
        return 1;
    }
    return game.run();
}
