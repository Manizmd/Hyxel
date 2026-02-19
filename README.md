# Hyxel

Small C++/SDL2 voxel game prototype with a software ray-cast renderer.

## Build

```bash
cmake -S . -B build
cmake --build build -j
```

## Run

```bash
./build/hyxel
```

## Controls

- Menu:
  - Left click: select button
  - `Play` -> choose `Single Player`, `Host`, or `Join`
  - In `Host`: set port, `Start Host`, then `Start Game`
  - In `Join`: set IP/port, then `Connect`
  - `Quit`: exit game
- In game:
  - `WASD`: move
  - `Mouse`: look around
  - `Space`: jump
  - `Left Ctrl` or `C` (hold): crouch
  - Auto-step: walk into short ledges to climb them
  - `F11` or `Alt+Enter`: toggle fullscreen
  - `Esc`: back to menu
