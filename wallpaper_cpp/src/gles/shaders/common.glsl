// 셰이더끼리 같이 쓰는 것 (gfx/shaders/common.hlsli 를 GLSL ES 3.00 으로 옮긴 것)
// C++ 가 각 셰이더 앞에 '#version 300 es' 와 함께 이 파일을 붙여서 컴파일함 (gles/gles_renderer.cpp)
//
// 좌표: D3D 판과 같게 '그림판 좌표'(왼쪽 위 0,0, 아래로 y 증가)로 계산함.
// GL 의 gl_FragCoord 는 왼쪽 아래가 0 이라서 uCanvasH 로 뒤집음.
precision highp float;
precision highp int;
precision highp sampler2D;
precision highp sampler2DArray;

const float PI = 3.14159265;

uniform int uCanvasH;              // 그림판 높이 (gl_FragCoord.y 를 뒤집을 때)

// 블랙홀 주변 은은한 빛 (common.hlsli BackgroundCB)
uniform vec3 uTint;                // 빛 색 (팔레트를 섞은 한 가지 색)
uniform int uSpotCount;            // 블랙홀 수 (0 또는 1)
uniform vec4 uSpot;                // 중심 x, y (그림판 좌표), 1/(그림자 반지름×3.2), -

uniform sampler2D uBackground;     // 빛을 뺀 우주 배경 (그림판 전체, 8비트, 위에서 아래 순서)

ivec2 CanvasPixel() {
    return ivec2(int(gl_FragCoord.x), uCanvasH - 1 - int(gl_FragCoord.y));
}

float SpotGlow(vec2 p) {
    if (uSpotCount == 0) return 0.0;
    float dm = length(p - uSpot.xy) * uSpot.z;
    return exp(-dm * dm) * 0.11;
}

ivec2 SpaceSize() { return textureSize(uBackground, 0); }

// 그림판 픽셀 하나의 배경색 (빛 빼고, 밖이면 검정)
vec3 SpaceRaw(ivec2 o, ivec2 dims) {
    if (o.x < 0 || o.y < 0 || o.x >= dims.x || o.y >= dims.y) return vec3(0.0);
    return texelFetch(uBackground, o, 0).rgb;
}

// 그림판 픽셀 하나의 배경색 (빛 포함)
vec3 SpaceAt(ivec2 o) {
    ivec2 dims = SpaceSize();
    if (o.x < 0 || o.y < 0 || o.x >= dims.x || o.y >= dims.y) return vec3(0.0);
    return clamp(SpaceRaw(o, dims) + SpotGlow(vec2(o)) * uTint, 0.0, 1.0);
}
