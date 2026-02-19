cmake_minimum_required(VERSION 3.16)
project(hyxel LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)
find_package(OpenGL REQUIRED)

add_executable(hyxel
    src/main.cpp
    src/game/Game.cpp
    src/net/NetworkSession.cpp
    src/render/ChunkMeshRenderer.cpp
    src/world/VoxelWorld.cpp
)

target_include_directories(hyxel PRIVATE
    include
    ${SDL2_INCLUDE_DIRS}
)

target_compile_options(hyxel PRIVATE ${SDL2_CFLAGS_OTHER})
target_link_libraries(hyxel PRIVATE ${SDL2_LIBRARIES} OpenGL::GL)
