// 블랙홀 한 프레임 (gfx/shaders/hole.hlsl 를 GLSL ES 3.00 으로 옮긴 것. 계산은 한 줄 한 줄 같음)
// 무거운 빛 길 계산은 C++ 가 미리 해서 텍스처로 넘겨 줌 (physics/blackhole_model.cpp).
// 여기서는 매 프레임 바뀌는 것만: 원반 무늬 회전, 언어 색 섞기, 합성, 별빛이 휜 배경 위에 얹기
uniform sampler2D uGeomA;          // dPhi, dOm, texRow, th        (RGBA32F)
uniform sampler2D uGeomB;          // dAmp, shadow, glow, -        (RGBA16F)
uniform sampler2D uLens;           // 이 픽셀에 보이는 별의 원래 위치 (RG32F, 영역 좌표)
uniform sampler2DArray uDiskTex;   // 원반 무늬 [장][단계·반지름 행][각도 1024] (R16F)

uniform float uTau0;               // 원반 무늬 0번 장의 섞기 위치 (0~1)
uniform float uColorRot;           // 원반 색이 돈 각도
uniform float uDim;                // 밝기 배율 (식으면 어두워짐)
uniform int uCount;                // 팔레트 색 수
uniform ivec2 uOrigin;             // 블랙홀 정사각형 왼쪽 위 (그림판 좌표)
uniform int uSize;                 // 정사각형 한 변
uniform int uBlackBg;              // 1 이면 배경 대신 검정 (비교용 스냅숏)
uniform vec4 uPalette[8];          // 언어 색 rgb + 비중 a (비중 합 1)
uniform vec4 uFxGlow;              // 플레어 때 빛 고리 둘레 빛 rgb (0 이면 없음), a: 그림 크기 비율

out vec4 fragColor;

const float FLOW_PERIOD = 9.0;
const float MIX_SHARPNESS = 2.5;
const int TEX_P = 1024;
const float HORIZON = 0.24;   // 그림자 반지름 (창 반지름 대비)

vec3 PaletteColor(float angle) {
    // 언어마다 비중만큼 원반 둘레를 나눠 맡고, 경계에서 부드럽게 섞임 (render.py palette_colors)
    if (uCount <= 1) return uPalette[0].rgb;
    vec3 acc = vec3(0.0);
    float norm = 0.0, cum = 0.0;
    for (int k = 0; k < 8; ++k) {
        if (k >= uCount) break;
        float f = uPalette[k].a;
        float center = 2.0 * PI * (cum + f * 0.5);
        cum += f;
        float m = f * exp(MIX_SHARPNESS * (cos(angle - center) - 1.0));
        acc += m * uPalette[k].rgb;
        norm += m;
    }
    return acc / max(norm, 1e-6);
}

float DiskTexture(float dPhi, float dOm, int row) {
    // 원반 무늬 표를 원반 회전대로 돌려서 읽음. 시간 차를 둔 두 장을 번갈아 섞음 (render.py _disk_tex)
    float pc = dPhi * (float(TEX_P) / (2.0 * PI));
    float acc = 0.0, w2 = 0.0;
    for (int layer = 0; layer < 2; ++layer) {
        float tau = fract(uTau0 + float(layer) * 0.5);
        float wl = sin(PI * tau);
        wl *= wl;
        if (wl < 1e-4) continue;
        float f = pc - dOm * (tau * FLOW_PERIOD * float(TEX_P) / (2.0 * PI)) + float(layer) * 377.0;
        float fi = floor(f);
        float a = f - fi;
        int i0 = int(fi) & (TEX_P - 1);
        int i1 = (i0 + 1) & (TEX_P - 1);
        float t0 = texelFetch(uDiskTex, ivec3(i0, row, layer), 0).r;
        float t1 = texelFetch(uDiskTex, ivec3(i1, row, layer), 0).r;
        acc += wl * (t0 * (1.0 - a) + t1 * a);
        w2 += wl * wl;
    }
    return 1.0 + acc / sqrt(w2);
}

vec3 LensedBackground(ivec2 p) {
    // 블랙홀 근처 배경 별빛을 휘게 (render.py BlackHoleRenderer.lens: 4점 선형 보간)
    if (uBlackBg != 0) return vec3(0.0);
    float n = float(uSize);
    vec2 l = clamp(texelFetch(uLens, p, 0).rg, 0.0, n - 1.001);
    ivec2 q = ivec2(l);
    vec2 f = l - vec2(q);
    ivec2 o = uOrigin + q;   // 그림판 밖은 검정 (render.py 와 같음)
    ivec2 dims = SpaceSize();
    vec3 c00 = SpaceRaw(o, dims), c10 = SpaceRaw(o + ivec2(1, 0), dims);
    vec3 c01 = SpaceRaw(o + ivec2(0, 1), dims), c11 = SpaceRaw(o + ivec2(1, 1), dims);
    vec3 raw = c00 * (1.0 - f.x) * (1.0 - f.y) + c10 * f.x * (1.0 - f.y) + c01 * (1.0 - f.x) * f.y + c11 * f.x * f.y;
    // 블랙홀 주변 빛은 아주 완만해서 가운데 한 번만 계산
    vec2 at = vec2(o) + f;
    bool inside = all(greaterThanEqual(at, vec2(0.0))) && all(lessThanEqual(at, vec2(dims) - 1.0));
    return clamp(raw + (inside ? SpotGlow(at) * uTint : vec3(0.0)), 0.0, 1.0);
}

float FlareGlowShape(ivec2 p) {
    // 플레어 주변 빛: 빛 고리 + 원반 안쪽 선 (effects.py _glow_shape)
    const float H = HORIZON;
    float scale = uFxGlow.a;
    float c = float(uSize - 1) * 0.5;
    vec2 q = (vec2(p) - c) / c;
    float x = q.x / scale, y = q.y / scale, r = length(vec2(x, y));
    float halfW = min(1.0, 1.4 * scale), halfH = min(1.0, H * 2.6 * scale);
    float win = clamp((halfW - abs(q.x)) / 0.15, 0.0, 1.0) * clamp((halfH - abs(q.y)) / 0.12, 0.0, 1.0);
    if (win <= 0.0) return 0.0;
    float rr = (r - H * 1.12) / (H * 0.14), yy = y / 0.03;   // pow(음수, 2) 는 GLSL/HLSL 에서 정의되지 않음
    float ring = exp(-rr * rr)
               + 0.3 * exp(-max(r - H, 0.0) / (H * 0.9)) * clamp((H * 2.3 - r) / (H * 0.9), 0.0, 1.0);
    float diskLine = 0.6 * exp(-yy * yy) * exp(-abs(x) / 0.4);
    float mask = clamp((r - H * 0.98) / (H * 0.04), 0.0, 1.0);
    float edge = clamp((1.0 - max(abs(q.x), abs(q.y))) / 0.1, 0.0, 1.0);
    return (ring + diskLine) * mask * edge * win;
}

vec3 Hole(ivec2 p) {
    vec4 ga = texelFetch(uGeomA, p, 0);
    vec4 gb = texelFetch(uGeomB, p, 0);
    float dPhi = ga.x, dOm = ga.y, th = ga.w;
    int row = int(ga.z + 0.5);
    float dAmp = gb.x, shadow = gb.y, ring = gb.z;

    vec3 bg = LensedBackground(p);
    if (dAmp <= 0.0 && shadow <= 0.0 && ring <= 0.0) return bg;   // 블랙홀 빛이 닿지 않는 픽셀

    float disk = dAmp > 0.0 ? dAmp * DiskTexture(dPhi, dOm, row) : 0.0;

    float lDisk = disk * 0.55, lRing = ring * 0.72;
    vec3 col;
    if (uCount <= 1) {
        col = uPalette[0].rgb;
    } else {
        col = (PaletteColor(dPhi - uColorRot) * lDisk + PaletteColor(th) * lRing) / max(lDisk + lRing, 1e-6);
    }

    // 원반과 번짐의 빛을 '더해서' 하나의 빛으로 합친 뒤 그림자 위에 얹음 (render.py _composite)
    float light = lDisk + lRing;
    float aLight = clamp(light * 1.8, 0.0, 1.0);
    float inten = clamp(light, 0.0, 1.5);
    float hot = 0.2 * inten * inten * inten;
    float k = 1.25 * inten / max(aLight, 1e-3);
    vec3 rgb = clamp(clamp(col * k + hot, 0.0, 1.0) * aLight, 0.0, 1.0);
    float a = clamp(aLight + (1.0 - aLight) * shadow, 0.0, 1.0);

    return rgb * uDim + (1.0 - a) * bg;
}

void main() {
    ivec2 p = CanvasPixel() - uOrigin;   // 블랙홀 정사각형 안의 픽셀
    vec3 col = Hole(p);
    if (any(greaterThan(uFxGlow.rgb, vec3(0.0)))) col += FlareGlowShape(p) * uFxGlow.rgb;
    fragColor = vec4(col, 1.0);
}
