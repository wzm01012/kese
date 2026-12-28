cmake_minimum_required(VERSION 3.20)
project(kese_v0_shahe LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -g")
set(CMAKE_C_FLAGS_RELEASE "-O2 -g")

find_package(OpenGL REQUIRED)
find_path(GLM_INCLUDE_DIR glm/glm.hpp REQUIRED)

# GLFW：Linux 走 pkg-config；Windows 交叉编译时用 GLFW 官方 CMake 包（glfw3_DIR 指向安装前缀）
if(WIN32)
    find_package(glfw3 3.3 CONFIG REQUIRED)
    set(KESE_GLFW_TARGET glfw)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GLFW REQUIRED IMPORTED_TARGET glfw3)
    set(KESE_GLFW_TARGET PkgConfig::GLFW)
endif()

# ---------- 第三方 ----------
add_library(glad STATIC third_party/glad/src/glad.c)
target_include_directories(glad PUBLIC third_party/glad/include)

add_library(imgui STATIC
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_glfw.cpp
    third_party/imgui/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui PUBLIC third_party/imgui third_party/imgui/backends)
target_link_libraries(imgui PUBLIC ${KESE_GLFW_TARGET} OpenGL::GL)

# ---------- 游戏本体 ----------
set(KESE_SOURCES
    src/main.cpp
    src/core/Audio.cpp
    src/core/Log.cpp
    src/core/Input.cpp
    src/gfx/Shader.cpp
    src/gfx/Mesh.cpp
    src/gfx/ModelLoader.cpp
    src/gfx/Texture.cpp
    src/gfx/RenderTargets.cpp
    src/gfx/ShadowMap.cpp
    src/gfx/Pipeline.cpp
    src/game/Room.cpp
    src/game/AlchemyLab.cpp
    src/game/AlchemyLabFx.cpp
    src/game/Courtyard.cpp
    src/game/Marsh.cpp
    src/game/CityBlock.cpp
    src/game/Run.cpp
    src/game/EnemyModel.cpp
    src/game/Shop.cpp
    src/game/Weapon.cpp
    src/game/Game.cpp
    src/game/Viewmodel.cpp
    src/game/AssetLibrary.cpp
    src/ui/Ui.cpp
    src/ui/Menu.cpp
    src/ui/Codex.cpp
    src/app/App.cpp
    src/verify/Verify.cpp
    src/verify/Capture.cpp
)

add_executable(kese_v0 ${KESE_SOURCES})
target_include_directories(kese_v0 PRIVATE
    src
    third_party/glad/include
    third_party/miniaudio
    third_party/stb
    ${GLM_INCLUDE_DIR}
)
target_link_libraries(kese_v0 PRIVATE glad imgui ${KESE_GLFW_TARGET} OpenGL::GL)
if(UNIX)
    target_link_libraries(kese_v0 PRIVATE m pthread dl)
elseif(WIN32)
    # miniaudio 的 WASAPI/WinMM 后端
    target_link_libraries(kese_v0 PRIVATE ole32 uuid winmm)
endif()

# 运行期资源：shader 与字体复制到可执行文件旁边
add_custom_command(TARGET kese_v0 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/shaders $<TARGET_FILE_DIR:kese_v0>/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:kese_v0>/assets
    COMMENT "复制 shaders / assets 到构建目录"
)
