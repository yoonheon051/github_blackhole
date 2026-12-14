#include "gles/gles_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

#include "gles_shaders.h"   // 빌드할 때 gles/shaders/* 로 만들어짐 (gles/shaders.cmake)
#include "physics/constants.h"
#include "scene/background.h"

namespace bh {
namespace {

constexpr int kMaxPaletteGl = 8;   // hole.frag 의 uPalette 크기 (D3D 판 kMaxPalette 와 같음)

GLuint Compile(GLenum type, const std::string& src, std::string& log) {
    GLuint s = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char buf[2048] = {};
        glGetShaderInfoLog(s, sizeof(buf), nullptr, buf);
        log = buf;
        glDeleteShader(s);
        return 0;
    }
    return s;
}

// '#version 300 es' + (프래그먼트 셰이더면 common.glsl) + 본문
GLuint Link(const char* vs, const char* fs, bool vsCommon, std::string& log) {
    const std::string head = "#version 300 es\n";
    const std::string vsrc = head + (vsCommon ? shaders::k_common_glsl : "") + vs;
    const std::string fsrc = head + shaders::k_common_glsl + fs;
    GLuint v = Compile(GL_VERTEX_SHADER, vsrc, log);
    if (!v) return 0;
    GLuint f = Compile(GL_FRAGMENT_SHADER, fsrc, log);
    if (!f) {
        glDeleteShader(v);
        return 0;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char buf[2048] = {};
        glGetProgramInfoLog(p, sizeof(buf), nullptr, buf);
        log = buf;
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

GLuint MakeTexture2D(GLint internalFmt, int w, int h, GLenum fmt, GLenum type, const void* data) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    // 실수 텍스처는 GLES 3.0 에서 걸러 읽기(filter)가 안 됨 → 가장 가까운 점. 셰이더는 texelFetch 만 씀
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, internalFmt, w, h, 0, fmt, type, data);
    return t;
}

void Bind(GLuint prog, const char* name, int unit, GLenum target, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(target, tex);
    glUniform1i(glGetUniformLocation(prog, name), unit);
}

}  // namespace

bool GlesRenderer::Fail(const std::string& what) {
    error_ = what;
    Release();
    return false;
}

bool GlesRenderer::Init(int canvasW, int canvasH, const HoleLayout& hole, const SceneParams& scene,
                        const phys::HoleGeometry& geometry, bool blackBg) {
    Release();
    error_.clear();
    canvasW_ = canvasW;
    canvasH_ = canvasH;
    hole_ = hole;
    scene_ = scene;
    blackBg_ = blackBg;
    tint_ = PaletteAverage(scene_.palette);

    glGenVertexArrays(1, &vao_);
    if (!CreatePrograms()) return false;
    if (!CreateDiskTexture()) return Fail("원반 무늬 텍스처 만들기 실패");
    if (!CreateBackground()) return Fail("배경 텍스처 만들기 실패");
    if (!UploadGeometry(geometry, geom_)) return Fail("블랙홀 텍스처 만들기 실패");

    // 사건 효과 빛 점: 인스턴스마다 FxSplat 하나 (x, y, sigma, amp | r, g, b, -)
    glGenVertexArrays(1, &fxVao_);
    glGenBuffers(1, &fxBuf_);
    glBindVertexArray(fxVao_);
    glBindBuffer(GL_ARRAY_BUFFER, fxBuf_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(FxSplat) * HoleEffects::kMaxSplats, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(FxSplat), reinterpret_cast<void*>(offsetof(FxSplat, x)));
    glVertexAttribDivisor(0, 1);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(FxSplat), reinterpret_cast<void*>(offsetof(FxSplat, r)));
    glVertexAttribDivisor(1, 1);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    if (glGetError() != GL_NO_ERROR) return Fail("GL 준비 중 오류");
    return true;
}

bool GlesRenderer::CreatePrograms() {
    std::string log;
    bgProg_ = Link(shaders::k_fullscreen_vert, shaders::k_background_frag, false, log);
    if (!bgProg_) return Fail("배경 셰이더: " + log);
    holeProg_ = Link(shaders::k_fullscreen_vert, shaders::k_hole_frag, false, log);
    if (!holeProg_) return Fail("블랙홀 셰이더: " + log);
    fxProg_ = Link(shaders::k_fx_vert, shaders::k_fx_frag, false, log);
    if (!fxProg_) return Fail("효과 셰이더: " + log);
    return true;
}

bool GlesRenderer::CreateDiskTexture() {
    // 원반 무늬 2장 × (단계 5 × 반지름 256) 행 × 각도 1024. 16비트 실수로 (GL 이 float → half 로 바꿔 올림, 5MB)
    const int rows = phys::TEX_LEVELS * phys::TEX_R, cols = phys::TEX_P;
    glGenTextures(1, &diskTex_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, diskTex_);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R16F, cols, rows, 2, 0, GL_RED, GL_FLOAT, nullptr);
    for (int layer = 0; layer < 2; ++layer) {
        const std::vector<float>& t = phys::DiskTexture(layer);   // 처음 한 번만 계산 (보통 첫 굽기 워커가 미리)
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, cols, rows, 1, GL_RED, GL_FLOAT, t.data());
    }
    return glGetError() == GL_NO_ERROR;
}

bool GlesRenderer::AddToBackground(const std::vector<uint32_t>& add) {
    if (blackBg_ || add.size() != static_cast<size_t>(canvasW_) * canvasH_) return false;
    const HoleSpot spot{static_cast<float>(hole_.cx), static_cast<float>(hole_.cy),
                        static_cast<float>(hole_.size / 2.0 * phys::HORIZON)};
    std::vector<uint32_t> pixels = MakeSpaceBackground(canvasW_, canvasH_, {spot});
    for (size_t i = 0; i < pixels.size(); ++i) {
        uint32_t v = pixels[i] & 0xFF000000u;
        for (int sh : {16, 8, 0}) {
            const uint32_t sum = std::min(255u, ((pixels[i] >> sh) & 255u) + ((add[i] >> sh) & 255u));
            v |= sum << sh;
        }
        pixels[i] = v;
    }
    glBindTexture(GL_TEXTURE_2D, bgTex_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, canvasW_, canvasH_, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return glGetError() == GL_NO_ERROR;
}

bool GlesRenderer::SetBackground(const std::vector<uint32_t>& pixels) {
    if (blackBg_ || pixels.size() != static_cast<size_t>(canvasW_) * canvasH_) return false;
    glBindTexture(GL_TEXTURE_2D, bgTex_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, canvasW_, canvasH_, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return glGetError() == GL_NO_ERROR;
}

bool GlesRenderer::CreateBackground() {
    std::vector<uint32_t> pixels;
    if (blackBg_) {
        pixels.assign(static_cast<size_t>(canvasW_) * canvasH_, 0xFF000000u);
    } else {
        const HoleSpot spot{static_cast<float>(hole_.cx), static_cast<float>(hole_.cy),
                            static_cast<float>(hole_.size / 2.0 * phys::HORIZON)};
        pixels = MakeSpaceBackground(canvasW_, canvasH_, {spot});
    }
    // MakeSpaceBackground 는 BGRA 바이트 순서. GLES 에는 BGRA 올리기가 없어서 RGBA 로 올리고 R·B 를 바꿔 읽게 함
    bgTex_ = MakeTexture2D(GL_RGBA8, canvasW_, canvasH_, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_RED);
    return glGetError() == GL_NO_ERROR;
}

bool GlesRenderer::UploadGeometry(const phys::HoleGeometry& g, Geometry& out) {
    const int s = hole_.size;
    const size_t n = static_cast<size_t>(s) * s;
    if (g.size != s || g.dPhi.size() != n) return false;
    std::vector<float> a(n * 4), b(n * 4), lens(n * 2);
    for (size_t i = 0; i < n; ++i) {
        a[i * 4 + 0] = g.dPhi[i];
        a[i * 4 + 1] = g.dOm[i];
        a[i * 4 + 2] = g.texRow[i];
        a[i * 4 + 3] = g.th[i];
        b[i * 4 + 0] = g.dAmp[i];
        b[i * 4 + 1] = g.shadow[i];
        b[i * 4 + 2] = g.glow[i];
        b[i * 4 + 3] = 0;
        lens[i * 2 + 0] = g.lensX[i];
        lens[i * 2 + 1] = g.lensY[i];
    }
    // 행 0 = 정사각형 맨 위 (셰이더가 그림판 좌표로 texelFetch 하므로 뒤집지 않음)
    out.a = MakeTexture2D(GL_RGBA32F, s, s, GL_RGBA, GL_FLOAT, a.data());
    out.b = MakeTexture2D(GL_RGBA16F, s, s, GL_RGBA, GL_FLOAT, b.data());
    out.lens = MakeTexture2D(GL_RG32F, s, s, GL_RG, GL_FLOAT, lens.data());
    if (glGetError() != GL_NO_ERROR) {
        DeleteGeometry(out);
        return false;
    }
    return true;
}

void GlesRenderer::DeleteGeometry(Geometry& g) {
    GLuint t[3] = {g.a, g.b, g.lens};
    glDeleteTextures(3, t);
    g = {};
}

void GlesRenderer::Release() {
    if (bgProg_) glDeleteProgram(bgProg_);
    if (holeProg_) glDeleteProgram(holeProg_);
    if (fxProg_) glDeleteProgram(fxProg_);
    bgProg_ = holeProg_ = fxProg_ = 0;
    if (bgTex_) glDeleteTextures(1, &bgTex_);
    if (diskTex_) glDeleteTextures(1, &diskTex_);
    bgTex_ = diskTex_ = 0;
    if (geom_.a || geom_.b || geom_.lens) DeleteGeometry(geom_);
    if (fxBuf_) glDeleteBuffers(1, &fxBuf_);
    if (fxVao_) glDeleteVertexArrays(1, &fxVao_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    fxBuf_ = fxVao_ = vao_ = 0;
    fxCount_ = 0;
}

bool GlesRenderer::ReplaceGeometry(const phys::HoleGeometry& baked, float scale, float kerr) {
    Geometry next;
    if (!UploadGeometry(baked, next)) return false;   // 실패하면 지금 그림을 그대로 씀
    DeleteGeometry(geom_);
    geom_ = next;
    scene_.scale = scale;
    scene_.kerr = kerr;
    return true;
}

bool GlesRenderer::SetLook(const Palette& palette, float dim) {
    bool same = dim == scene_.dim && palette.size() == scene_.palette.size();
    for (size_t i = 0; same && i < palette.size(); ++i) {
        same = palette[i].weight == scene_.palette[i].weight && palette[i].color == scene_.palette[i].color;
    }
    if (same) return false;
    scene_.palette = palette;
    scene_.dim = dim;
    return true;
}

void GlesRenderer::SetTint(const Rgb& tint) { tint_ = tint; }

void GlesRenderer::SetEffects(const std::vector<FxSplat>& splats, const Rgb& glow) {
    fxGlow_ = glow;
    fxCount_ = static_cast<GLsizei>(std::min(splats.size(), HoleEffects::kMaxSplats));
    if (fxCount_ == 0 || !fxBuf_) return;
    glBindBuffer(GL_ARRAY_BUFFER, fxBuf_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(FxSplat) * fxCount_, splats.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void GlesRenderer::SetCommonUniforms(GLuint prog) const {
    glUniform1i(glGetUniformLocation(prog, "uCanvasH"), canvasH_);
    const bool glow = !blackBg_;
    glUniform3f(glGetUniformLocation(prog, "uTint"), glow ? tint_[0] : 0, glow ? tint_[1] : 0, glow ? tint_[2] : 0);
    glUniform1i(glGetUniformLocation(prog, "uSpotCount"), glow ? 1 : 0);
    const float radius = static_cast<float>(hole_.size / 2.0 * phys::HORIZON);
    glUniform4f(glGetUniformLocation(prog, "uSpot"), static_cast<float>(hole_.cx), static_cast<float>(hole_.cy),
                1.0f / std::max(radius * kGlowReach, 1e-3f), 0);
}

void GlesRenderer::Draw(double tw) {
    if (!ready()) return;
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(vao_);

    // 1) 배경 (그림판 전체)
    glViewport(0, 0, canvasW_, canvasH_);
    glUseProgram(bgProg_);
    SetCommonUniforms(bgProg_);
    Bind(bgProg_, "uBackground", 4, GL_TEXTURE_2D, bgTex_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // 2) 블랙홀 정사각형. GL 뷰포트는 왼쪽 아래 기준이라 y 를 뒤집음
    const int x0 = hole_.cx - hole_.size / 2, y0 = hole_.cy - hole_.size / 2;
    glViewport(x0, canvasH_ - y0 - hole_.size, hole_.size, hole_.size);
    glUseProgram(holeProg_);
    SetCommonUniforms(holeProg_);
    // double 로 계산해서 오래 켜 둬도 정확 (D3D 판과 같음)
    const double tau0 = tw / phys::FLOW_PERIOD - std::floor(tw / phys::FLOW_PERIOD);
    const double rot = std::fmod(tw * 0.5, 2 * phys::kPi);
    glUniform1f(glGetUniformLocation(holeProg_, "uTau0"), static_cast<float>(tau0));
    glUniform1f(glGetUniformLocation(holeProg_, "uColorRot"), static_cast<float>(rot));
    glUniform1f(glGetUniformLocation(holeProg_, "uDim"), scene_.dim);
    const int count = static_cast<int>(std::min<size_t>(scene_.palette.size(), kMaxPaletteGl));
    glUniform1i(glGetUniformLocation(holeProg_, "uCount"), count);
    glUniform2i(glGetUniformLocation(holeProg_, "uOrigin"), x0, y0);
    glUniform1i(glGetUniformLocation(holeProg_, "uSize"), hole_.size);
    glUniform1i(glGetUniformLocation(holeProg_, "uBlackBg"), blackBg_ ? 1 : 0);
    float pal[kMaxPaletteGl][4] = {};
    for (int k = 0; k < count; ++k) {
        std::memcpy(pal[k], scene_.palette[k].color.data(), sizeof(float) * 3);
        pal[k][3] = scene_.palette[k].weight;
    }
    glUniform4fv(glGetUniformLocation(holeProg_, "uPalette"), kMaxPaletteGl, &pal[0][0]);
    glUniform4f(glGetUniformLocation(holeProg_, "uFxGlow"), fxGlow_[0], fxGlow_[1], fxGlow_[2], scene_.scale);
    Bind(holeProg_, "uGeomA", 0, GL_TEXTURE_2D, geom_.a);
    Bind(holeProg_, "uGeomB", 1, GL_TEXTURE_2D, geom_.b);
    Bind(holeProg_, "uLens", 2, GL_TEXTURE_2D, geom_.lens);
    Bind(holeProg_, "uDiskTex", 3, GL_TEXTURE_2D_ARRAY, diskTex_);
    Bind(holeProg_, "uBackground", 4, GL_TEXTURE_2D, bgTex_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // 3) 사건 효과 빛 점: 더하기 블렌딩 (8비트 화면이라 1 을 넘으면 1 로 잘림 = D3D 판과 같음)
    if (fxCount_ > 0) {
        glUseProgram(fxProg_);
        glUniform1i(glGetUniformLocation(fxProg_, "uSize"), hole_.size);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
        glBindVertexArray(fxVao_);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, fxCount_);
        glDisable(GL_BLEND);
    }
    glBindVertexArray(0);
}

std::vector<uint32_t> GlesRenderer::ReadPixelsBgra() const {
    const size_t w = static_cast<size_t>(canvasW_), h = static_cast<size_t>(canvasH_);
    std::vector<uint8_t> rgba(w * h * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, canvasW_, canvasH_, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    std::vector<uint32_t> out(w * h);
    for (size_t y = 0; y < h; ++y) {
        const uint8_t* src = &rgba[(h - 1 - y) * w * 4];   // GL 은 아래 줄부터
        for (size_t x = 0; x < w; ++x) {
            const uint8_t* p = src + x * 4;
            out[y * w + x] = 0xFF000000u | (uint32_t(p[0]) << 16) | (uint32_t(p[1]) << 8) | p[2];
        }
    }
    return out;
}

}  // namespace bh
