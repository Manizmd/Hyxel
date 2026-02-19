# Hyxel

Small C++/SDL2 voxel game prototype using OpenGL chunk quad meshing.
Includes face culling, chunk streaming, infinite world generation, and in-game UI menus.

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

- Menus:
  - Left click: button select
  - Main menu: `Play`, `Quit`
  - Play menu: `Single Player`, `Host`, `Join`, `Back`
- In game:
  - `WASD`: move
  - `Mouse`: look around
  - `Space`: jump
  - `Left Ctrl` or `C` (hold): crouch
  - Auto-step: climb short ledges
  - `F11` or `Alt+Enter`: toggle fullscreen
  - `Esc`: back to menu
  - FPS is shown top-right on screen
