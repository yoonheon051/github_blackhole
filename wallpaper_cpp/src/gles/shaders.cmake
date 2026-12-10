# gles 렌더러를 쓰는 CMake 프로젝트가 include 하는 것 (리눅스 판, Android)
#   include(<wallpaper_cpp>/src/gles/shaders.cmake)
#   bh_embed_shaders(<타깃>)   → 타깃이 "gles_shaders.h" 를 include 할 수 있게 됨
set(BH_GLES_DIR ${CMAKE_CURRENT_LIST_DIR})
function(bh_embed_shaders target)
    set(dir ${BH_GLES_DIR}/shaders)
    set(out_dir ${CMAKE_CURRENT_BINARY_DIR}/gles_gen)
    set(out ${out_dir}/gles_shaders.h)
    file(GLOB srcs ${dir}/*.glsl ${dir}/*.vert ${dir}/*.frag)
    add_custom_command(
        OUTPUT ${out}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${out_dir}
        COMMAND ${CMAKE_COMMAND} -DSHADER_DIR=${dir} -DOUT=${out} -P ${BH_GLES_DIR}/embed_shaders.cmake
        DEPENDS ${srcs} ${BH_GLES_DIR}/embed_shaders.cmake
        COMMENT "GLSL 셰이더 넣기")
    add_custom_target(${target}_shaders DEPENDS ${out})
    add_dependencies(${target} ${target}_shaders)
    target_include_directories(${target} PRIVATE ${out_dir})
endfunction()
