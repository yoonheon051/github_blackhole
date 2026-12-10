# 블랙홀 라이브 배경화면 - 네이티브 부분 (Android Gradle 이 NDK 로 빌드)
# 물리·장면·GLES 렌더러는 Windows/리눅스 판과 같은 wallpaper_cpp/src 를 그대로 씀
cmake_minimum_required(VERSION 3.22.1)
project(blackhole LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# android/app/src/main/cpp → 저장소 맨 위
get_filename_component(BH_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../../../.. ABSOLUTE)
set(BH_SRC ${BH_ROOT}/wallpaper_cpp/src)
include(${BH_SRC}/gles/shaders.cmake)

add_library(blackhole SHARED
    jni_bridge.cpp
    wallpaper_engine.cpp
    ${BH_SRC}/physics/blackhole_model.cpp
    ${BH_SRC}/physics/fft.cpp
    ${BH_SRC}/scene/palette.cpp
    ${BH_SRC}/scene/background.cpp
    ${BH_SRC}/scene/effects.cpp
    ${BH_SRC}/scene/hole_controller.cpp
    ${BH_SRC}/scene/state_source.cpp
    ${BH_SRC}/common/json.cpp
    ${BH_SRC}/gles/gles_renderer.cpp
    ${BH_SRC}/gles/live_scene.cpp
)
target_include_directories(blackhole PRIVATE ${BH_SRC} ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(blackhole PRIVATE -Wall -Wextra)
bh_embed_shaders(blackhole)
target_link_libraries(blackhole PRIVATE GLESv3 EGL android log)
# 16KB 페이지 기기(Android 15+) 대응
target_link_options(blackhole PRIVATE "-Wl,-z,max-page-size=16384")
