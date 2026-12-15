# 블랙홀 - 리눅스용 C++ (OpenGL ES 3 / EGL)
#   blackhole_linux         : GNOME 배경화면 (정지 그림 / Hanabi 영상)
#   blackhole_gles_snapshot : GLES 렌더러 확인용 스냅숏 (CI 에서 셰이더가 도는지 확인)
#   blackhole_profile       : 깃허브 프로필 GIF·WebP (깃허브 조회 + 그리기 + 인코딩, Actions 의 profile.yml)
#   bh_quality_test, bh_shader_constants_test : 시험 (.github/workflows/ci.yml)
# 그리기는 src/gles 의 GLES 렌더러·셰이더 (프로필 이미지도 같은 것)
#
#   sudo apt install cmake g++ libegl-dev libgles-dev libegl-mesa0 libcurl4-openssl-dev zlib1g-dev
#   (프로필 이미지: libwebp-dev, 영상: gstreamer1.0-tools gstreamer1.0-plugins-good)
#   cmake -S wallpaper_cpp/linux -B build_linux -DCMAKE_BUILD_TYPE=Release && cmake --build build_linux -j
cmake_minimum_required(VERSION 3.21)
project(blackhole_linux LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(BH_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../src)
include(${BH_SRC}/gles/shaders.cmake)

find_package(PkgConfig REQUIRED)
pkg_check_modules(EGL REQUIRED IMPORTED_TARGET egl)
pkg_check_modules(GLES REQUIRED IMPORTED_TARGET glesv2)
find_package(Threads REQUIRED)
find_package(CURL REQUIRED)
find_package(ZLIB REQUIRED)
pkg_check_modules(WEBP IMPORTED_TARGET libwebp libwebpmux)   # 프로필 이미지만 씀 (없으면 그것만 빼고 빌드)

# Windows 판과 같이 쓰는 코드 (플랫폼과 무관) + GLES 렌더러
add_library(bh_core STATIC
    ${BH_SRC}/physics/blackhole_model.cpp
    ${BH_SRC}/physics/sky_lens.cpp
    ${BH_SRC}/physics/fft.cpp
    ${BH_SRC}/scene/palette.cpp
    ${BH_SRC}/scene/background.cpp
    ${BH_SRC}/scene/effects.cpp
    ${BH_SRC}/scene/galaxy_band.cpp
    ${BH_SRC}/scene/hole_controller.cpp
    ${BH_SRC}/scene/state_source.cpp
    ${BH_SRC}/common/json.cpp
    ${BH_SRC}/github/contrib_languages.cpp
    ${BH_SRC}/github/github_calc.cpp
    ${BH_SRC}/gles/gles_renderer.cpp
    ${BH_SRC}/gles/live_scene.cpp
)
target_include_directories(bh_core PUBLIC ${BH_SRC})
target_link_libraries(bh_core PUBLIC PkgConfig::GLES Threads::Threads)
target_compile_options(bh_core PRIVATE -Wall -Wextra)
bh_embed_shaders(bh_core)

add_executable(blackhole_gles_snapshot
    src/snapshot_main.cpp
    src/egl_offscreen.cpp
    src/image_io.cpp
)
target_link_libraries(blackhole_gles_snapshot PRIVATE bh_core PkgConfig::EGL ZLIB::ZLIB)
target_compile_options(blackhole_gles_snapshot PRIVATE -Wall -Wextra)

add_executable(blackhole_linux
    src/linux_main.cpp
    src/github_values.cpp
    src/gnome.cpp
    src/egl_offscreen.cpp
    src/image_io.cpp
)
target_link_libraries(blackhole_linux PRIVATE bh_core PkgConfig::EGL CURL::libcurl ZLIB::ZLIB)
target_compile_options(blackhole_linux PRIVATE -Wall -Wextra)
# gh 도 --login 도 없을 때 git remote 에서 저장소 주인을 찾으려고
get_filename_component(BH_REPO_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../.. ABSOLUTE)
target_compile_definitions(blackhole_linux PRIVATE BH_REPO_DIR="${BH_REPO_DIR}")

# 깃허브 프로필 GIF·WebP: 깃허브 조회, 그리기, 인코딩 (.github/workflows/profile.yml)
if(WEBP_FOUND)
    add_executable(blackhole_profile
        src/profile_main.cpp
        src/anim_encode.cpp
        src/github_values.cpp
        src/gnome.cpp
        src/egl_offscreen.cpp
    )
    target_link_libraries(blackhole_profile PRIVATE bh_core PkgConfig::EGL CURL::libcurl PkgConfig::WEBP)
    target_compile_options(blackhole_profile PRIVATE -Wall -Wextra)
    target_compile_definitions(blackhole_profile PRIVATE BH_REPO_DIR="${BH_REPO_DIR}")
else()
    message(STATUS "libwebp 가 없어서 blackhole_profile(프로필 이미지)은 빼고 빌드 (sudo apt install libwebp-dev)")
endif()

# 시험 (CI 에서 씀): constants.h 와 두 셰이더(HLSL·GLSL)에 적힌 같은 이름의 값이 같은지
add_executable(bh_shader_constants_test ../tests/shader_constants_test.cpp)
target_include_directories(bh_shader_constants_test PRIVATE ${BH_SRC})
target_compile_definitions(bh_shader_constants_test PRIVATE BH_SRC_DIR="${BH_SRC}")
target_compile_options(bh_shader_constants_test PRIVATE -Wall -Wextra)

# 화질 단계 시험 (Windows 판 scene/quality.*, 로그는 시험용으로 바꿔 끼움)
add_executable(bh_quality_test ../tests/quality_test.cpp ${BH_SRC}/scene/quality.cpp)
target_include_directories(bh_quality_test PRIVATE ../tests/stub ${BH_SRC})
target_compile_options(bh_quality_test PRIVATE -Wall -Wextra)
