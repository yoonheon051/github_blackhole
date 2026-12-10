// 깃허브 사건 효과의 빛 점 (gfx/shaders/fx.hlsl). 점 하나 = 인스턴스 하나 = 3σ 크기 사각형 하나
// GLES 3.0 에는 StructuredBuffer 가 없어서 점 정보는 인스턴스 정점 속성으로 받음 (FxSplat 32바이트 그대로)
layout(location = 0) in vec4 aPosSigmaAmp;   // x, y (그림 좌표 -1~1), sigma, amp
layout(location = 1) in vec3 aColor;

uniform int uSize;

out vec2 vD;      // 중심에서 떨어진 거리 (σ 단위)
out vec3 vCol;

const float REACH = 3.0;

void main() {
    vec2 corner = vec2((gl_VertexID & 1) != 0 ? 1.0 : -1.0, (gl_VertexID & 2) != 0 ? 1.0 : -1.0);
    float n = float(uSize);
    float c = (n - 1.0) * 0.5;
    vec2 X = c + aPosSigmaAmp.xy * c + corner * (REACH * aPosSigmaAmp.z * c);   // 픽셀 번호 좌표
    gl_Position = vec4((X.x + 0.5) / n * 2.0 - 1.0, 1.0 - (X.y + 0.5) / n * 2.0, 0.0, 1.0);
    vD = corner * REACH;
    vCol = aColor * aPosSigmaAmp.w;
}
