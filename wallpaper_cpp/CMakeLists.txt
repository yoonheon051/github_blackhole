# 블랙홀 움직이는 배경화면 (C++ / Direct3D 11)
# 빌드: cmake --preset vs2022 && cmake --build --preset release
cmake_minimum_required(VERSION 3.21)
project(blackhole_wallpaper LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # VC++ 런타임 설치 없이 exe 하나로 돌게

# ---------------- HLSL 셰이더를 빌드할 때 미리 컴파일 ----------------
# 실행 중에 컴파일하면 d3dcompiler DLL(수 MB)을 메모리에 올려야 해서, 빌드 때 바이트코드 헤더로 만들어 exe 에 넣음
file(GLOB _fxc_hints "C:/Program Files (x86)/Windows Kits/10/bin/10.*/x64")
list(SORT _fxc_hints ORDER DESCENDING)
find_program(FXC fxc HINTS ${_fxc_hints} REQUIRED)

set(SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/gfx/shaders)
set(SHADER_OUT ${CMAKE_CURRENT_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${SHADER_OUT})

# (파일, 진입점, 프로필, 출력 이름)
set(SHADERS
    "fullscreen.hlsl|VSMain|vs_5_0|fullscreen_vs"
    "background.hlsl|PSMain|ps_5_0|background_ps"
    "hole.hlsl|PSMain|ps_5_0|hole_ps"
    "fx.hlsl|VSMain|vs_5_0|fx_vs"
    "fx.hlsl|PSMain|ps_5_0|fx_ps"
    "band.hlsl|VSMain|vs_5_0|band_vs"
)
set(SHADER_HEADERS)
foreach(entry IN LISTS SHADERS)
    string(REPLACE "|" ";" parts ${entry})
    list(GET parts 0 file)
    list(GET parts 1 entry_point)
    list(GET parts 2 profile)
    list(GET parts 3 name)
    set(out ${SHADER_OUT}/${name}.h)
    add_custom_command(
        OUTPUT ${out}
        COMMAND ${FXC} /nologo /O3 /Qstrip_reflect /Qstrip_debug /T ${profile} /E ${entry_point}
                /Vn g_${name} /Fh ${out} ${SHADER_DIR}/${file}
        DEPENDS ${SHADER_DIR}/${file} ${SHADER_DIR}/common.hlsli
        COMMENT "HLSL ${file} (${entry_point}) → ${name}.h"
        VERBATIM)
    list(APPEND SHADER_HEADERS ${out})
endforeach()
add_custom_target(shaders DEPENDS ${SHADER_HEADERS})

# ---------------- 실행 파일 ----------------
add_executable(blackhole_wallpaper WIN32
    src/main.cpp
    src/common/log.cpp
    src/common/json.cpp
    src/platform/desktop_host.cpp
    src/platform/wallpaper_window.cpp
    src/platform/power.cpp
    src/platform/updater.cpp
    src/gfx/gpu.cpp
    src/gfx/renderer.cpp
    src/physics/fft.cpp
    src/physics/blackhole_model.cpp
    src/physics/sky_lens.cpp
    src/scene/palette.cpp
    src/scene/background.cpp
    src/scene/quality.cpp
    src/scene/state_source.cpp
    src/scene/hole_controller.cpp
    src/scene/effects.cpp
    src/scene/galaxy_band.cpp
    src/net/github_client.cpp
    src/github/contrib_languages.cpp
    src/github/github_calc.cpp
    src/github/triggers.cpp
    src/app.manifest
)
add_dependencies(blackhole_wallpaper shaders)
target_include_directories(blackhole_wallpaper PRIVATE src ${SHADER_OUT})
# 자동 업데이트가 확인할 저장소: Actions 에서 빌드하면 그 저장소(Fork 면 내 저장소), 아니면 원래 저장소
set(BH_UPDATE_REPO "$ENV{GITHUB_REPOSITORY}")
if(NOT BH_UPDATE_REPO)
    set(BH_UPDATE_REPO "yoonheon051/github_blackhole")
endif()
target_compile_definitions(blackhole_wallpaper PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
                           BH_UPDATE_REPO="${BH_UPDATE_REPO}")
target_compile_options(blackhole_wallpaper PRIVATE /W4 /permissive- /utf-8 /EHsc)
target_link_libraries(blackhole_wallpaper PRIVATE d3d11 dxgi user32 gdi32 shell32 ole32 winhttp bcrypt)
set_target_properties(blackhole_wallpaper PROPERTIES OUTPUT_NAME blackhole)
