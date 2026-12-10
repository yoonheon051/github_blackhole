#pragma once
// 화면 없이 GLES 3 으로 그리기 (리눅스). EGL surfaceless(Mesa) 로 컨텍스트를 만들고
// 그림판 크기의 프레임버퍼(RGBA8)에 그림. GPU 가 없어도 Mesa 의 llvmpipe(CPU)로 돎
#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <string>

namespace bh {

class EglOffscreen {
public:
    ~EglOffscreen();
    bool Init(int w, int h, std::string& err);   // 컨텍스트 + 프레임버퍼. 성공하면 프레임버퍼가 바인드된 상태
    std::string Renderer() const;                // GL_RENDERER (기록용)
    int width() const { return w_; }
    int height() const { return h_; }

private:
    EGLDisplay dpy_ = EGL_NO_DISPLAY;
    EGLContext ctx_ = EGL_NO_CONTEXT;
    GLuint fbo_ = 0, color_ = 0;
    int w_ = 0, h_ = 0;
};

}  // namespace bh
