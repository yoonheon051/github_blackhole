// 블랙홀 한 프레임 (render.py BlackHoleRenderer.compute + 예전 blackhole.py MonitorHole.draw 를 옮긴 것)
// 무거운 빛 길 계산은 C++ 가 켤 때 미리 해서 텍스처로 넘겨 줌 (physics/blackhole_model.cpp).
// 여기서는 매 프레임 바뀌는 것만: 원반 무늬 회전, 언어 색 섞기, 합성, 별빛이 휜 배경 위에 얹기
#include "common.hlsli"

Texture2D<float4> gGeomA : register(t0);        // dPhi, dOm, texRow, th
Texture2D<float4> gGeomB : register(t1);        // dAmp, shadow, glow, -
Texture2D<float2> gLens : register(t2);         // 별빛 휘기: 이 픽셀에 보이는 별의 원래 위치 (영역 좌표)
Texture2DArray<float> gDiskTex : register(t3);  // 원반 무늬 [장][단계·반지름 행][각도 1024]

static const float FLOW_PERIOD = 9.0;
static const float MIX_SHARPNESS = 2.5;
static const int TEX_P = 1024;
static const float HORIZON = 0.24;   // 그림자 반지름 (창 반지름 대비)

float3 PaletteColor(float angle) {
    // 언어마다 비중만큼 원반 둘레를 나눠 맡고, 경계에서 부드럽게 섞임 (render.py palette_colors)
    if (gCount <= 1) return gPalette[0].rgb;
    float3 acc = 0;
    float norm = 0, cum = 0;
    [loop] for (uint k = 0; k < gCount; ++k) {
        float f = gPalette[k].a;
        float center = 2 * PI * (cum + f * 0.5);
        cum += f;
        float m = f * exp(MIX_SHARPNESS * (cos(angle - center) - 1));
        acc += m * gPalette[k].rgb;
        norm += m;
    }
    return acc / max(norm, 1e-6);
}

float DiskTexture(float dPhi, float dOm, int row) {
    // 원반 무늬 표를 원반 회전대로 돌려서 읽음. 안쪽이 빨리 돌아 결이 늘어나며 흐름.
    // 계속 돌리면 결이 동심원처럼 감기므로, 시간 차를 둔 두 장을 번갈아 섞음 (render.py _disk_tex)
    float pc = dPhi * (TEX_P / (2 * PI));
    float acc = 0, w2 = 0;
    [unroll] for (int layer = 0; layer < 2; ++layer) {
        float tau = frac(gTau0 + layer * 0.5);
        float wl = sin(PI * tau);
        wl *= wl;
        if (wl < 1e-4) continue;
        float f = pc - dOm * (tau * FLOW_PERIOD * TEX_P / (2 * PI)) + layer * 377.0;
        float fi = floor(f);
        float a = f - fi;
        int i0 = int(fi) & (TEX_P - 1);
        int i1 = (i0 + 1) & (TEX_P - 1);
        float t0 = gDiskTex.Load(int4(i0, row, layer, 0));
        float t1 = gDiskTex.Load(int4(i1, row, layer, 0));
        acc += wl * (t0 * (1 - a) + t1 * a);
        w2 += wl * wl;
    }
    return 1.0 + acc / sqrt(w2);
}

float3 LensedBackground(int2 p) {
    // 블랙홀 근처 배경 별빛을 휘게 (render.py BlackHoleRenderer.lens: 4점 선형 보간)
    if (gBlackBg & 1) return 0;
    uint2 dims = SpaceSize();
    if (gBlackBg & 2) {
        // 화면 전체 렌즈: 정사각형 밖 하늘도 읽음 (거울처럼 접어서). 빛은 휘지 않은 제자리에 (정사각형 밖 배경과 같게)
        float2 s = float2(gOrigin) + gLens.Load(int3(p, 0));
        float2 period = 2.0 * float2(dims);
        s = s - period * floor(s / period);
        s = s >= float2(dims) ? period - s - 1 : s;
        float2 here = float2(gOrigin + p);
        return saturate(SpaceRawAt(s, dims) + SpotGlow(here) * gTint.rgb);
    }
    float n = (float)gSize;
    float2 l = clamp(gLens.Load(int3(p, 0)), 0, n - 1.001);
    int2 q = int2(l);
    float2 f = l - q;
    int2 o = gOrigin + q;   // 그림판 밖은 검정 (render.py 와 같음)
    float3 c00 = SpaceRaw(o, dims), c10 = SpaceRaw(o + int2(1, 0), dims);
    float3 c01 = SpaceRaw(o + int2(0, 1), dims), c11 = SpaceRaw(o + int2(1, 1), dims);
    float3 raw = c00 * (1 - f.x) * (1 - f.y) + c10 * f.x * (1 - f.y) + c01 * (1 - f.x) * f.y + c11 * f.x * f.y;
    // 블랙홀 주변 빛은 아주 완만해서 4점마다 계산하지 않고 가운데 한 번만 (WARP 처럼 CPU 로 그릴 때 4배 가벼움)
    float2 at = float2(o) + f;
    bool inside = all(at >= 0) && all(at <= float2(dims) - 1);
    return saturate(raw + (inside ? SpotGlow(at) * gTint.rgb : 0));
}

float FlareGlowShape(int2 p) {
    // 플레어 주변 빛: 빛 고리 + 원반 안쪽 선 (effects.py _glow_shape, 원반 선 방향으로 길쭉한 칸 안)
    const float H = HORIZON;
    float scale = gFxGlow.a;
    float c = (gSize - 1) * 0.5;
    float2 q = (float2(p) - c) / c;   // 그림 좌표 (-1 ~ 1). 블랙홀 기울기(ROLL_DEG)는 0
    float x = q.x / scale, y = q.y / scale, r = length(float2(x, y));
    float halfW = min(1.0, 1.4 * scale), halfH = min(1.0, H * 2.6 * scale);
    float win = saturate((halfW - abs(q.x)) / 0.15) * saturate((halfH - abs(q.y)) / 0.12);
    if (win <= 0) return 0;
    float rr = (r - H * 1.12) / (H * 0.14), yy = y / 0.03;   // pow(음수, 2) 는 GLSL/HLSL 에서 정의되지 않음
    float ring = exp(-rr * rr)
               + 0.3 * exp(-max(r - H, 0) / (H * 0.9)) * saturate((H * 2.3 - r) / (H * 0.9));
    float diskLine = 0.6 * exp(-yy * yy) * exp(-abs(x) / 0.4);
    float mask = saturate((r - H * 0.98) / (H * 0.04));
    float edge = saturate((1 - max(abs(q.x), abs(q.y))) / 0.1);
    return (ring + diskLine) * mask * edge * win;
}

float3 Hole(int2 p) {
    float4 ga = gGeomA.Load(int3(p, 0));
    float4 gb = gGeomB.Load(int3(p, 0));
    float dPhi = ga.x, dOm = ga.y, th = ga.w;
    int row = int(ga.z + 0.5);
    float dAmp = gb.x, shadow = gb.y, ring = gb.z;

    float3 bg = LensedBackground(p);
    if (dAmp <= 0 && shadow <= 0 && ring <= 0) return bg;   // 블랙홀 빛이 닿지 않는 픽셀

    float disk = dAmp > 0 ? dAmp * DiskTexture(dPhi, dOm, row) : 0;

    // 색: 원반 색은 원반과 같이 돌고, 고정 빛 색은 화면 기준 각도로
    float lDisk = disk * 0.55, lRing = ring * 0.72;
    float3 col;
    if (gCount <= 1) {
        col = gPalette[0].rgb;
    } else {
        col = (PaletteColor(dPhi - gColorRot) * lDisk + PaletteColor(th) * lRing) / max(lDisk + lRing, 1e-6);
    }

    // 원반과 번짐의 빛을 '더해서' 하나의 빛으로 합친 뒤 그림자 위에 얹음 (render.py _composite)
    float light = lDisk + lRing;
    float aLight = saturate(light * 1.8);
    float inten = clamp(light, 0, 1.5);
    float hot = 0.2 * inten * inten * inten;
    float k = 1.25 * inten / max(aLight, 1e-3);   // 불투명도로 나눠 두면 아래에서 곱할 때 원래 밝기가 됨
    float3 rgb = saturate(saturate(col * k + hot) * aLight);
    float a = saturate(aLight + (1 - aLight) * shadow);

    // 블랙홀 빛 × 밝기 + 배경 × (1 − 불투명도)
    return rgb * gDim + (1 - a) * bg;
}

float4 PSMain(VSOut i) : SV_Target {
    int2 p = int2(i.pos.xy) - gOrigin;   // 블랙홀 정사각형 안의 픽셀
    float3 col = Hole(p);
    [branch] if (any(gFxGlow.rgb > 0)) col += FlareGlowShape(p) * gFxGlow.rgb;   // 사건 효과 (플레어 때만)
    return float4(col, 1);
}
