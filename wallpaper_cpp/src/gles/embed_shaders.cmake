# GLSL 파일들을 C++ 헤더 하나(raw 문자열)로 묶음. 리눅스·Android CMake 가 같이 씀
#   cmake -DSHADER_DIR=... -DOUT=.../gles_shaders.h -P embed_shaders.cmake
# 실행 중에 파일을 찾지 않게 셰이더를 실행 파일(.so)에 넣어 둠 (D3D 판이 바이트코드 헤더를 넣는 것과 같은 이유)
set(names common.glsl fullscreen.vert background.frag hole.frag fx.vert fx.frag)
set(out "// 자동 생성 (gles/embed_shaders.cmake). 고치려면 gles/shaders/*.glsl 을 고칠 것\n#pragma once\nnamespace bh::shaders {\n")
foreach(name IN LISTS names)
    file(READ ${SHADER_DIR}/${name} body)
    string(MAKE_C_IDENTIFIER ${name} id)
    string(APPEND out "inline constexpr const char* k_${id} = R\"GLSL(\n${body})GLSL\";\n")
endforeach()
string(APPEND out "}  // namespace bh::shaders\n")
file(WRITE ${OUT}.tmp "${out}")
execute_process(COMMAND ${CMAKE_COMMAND} -E copy_if_different ${OUT}.tmp ${OUT})
file(REMOVE ${OUT}.tmp)
