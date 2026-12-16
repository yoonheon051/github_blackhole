// 셰이더끼리 같이 쓰는 것

struct VSOut {
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;   // 뷰포트 안에서 (0,0) 왼쪽 위 ~ (1,1) 오른쪽 아래
};

static const float PI = 3.14159265;

// 블랙홀 한 개를 그릴 때 값 (C++ 의 HoleConstants 와 순서·크기가 같아야 함, 16바이트 단위)
cbuffer HoleCB : register(b0) {
    float  gTau0;         // 원반 무늬 0번 장의 섞기 위치 (0~1). 1번 장은 +0.5
    float  gColorRot;     // 원반 색이 돈 각도 (tw·0.5, 2π 로 나눈 나머지)
    float  gDim;          // 밝기 배율 (식으면 어두워짐)
    uint   gCount;        // 팔레트 색 수
    int2   gOrigin;       // 블랙홀 정사각형 왼쪽 위 (그림판 좌표)
    uint   gSize;         // 정사각형 한 변
    uint   gBlackBg;      // 1: 배경 대신 검정 (비교용 스냅숏), 2: 화면 전체 렌즈 (gLens 를 정사각형 밖까지 읽음)
    float4 gPalette[8];   // 언어 색 rgb + 비중 a (비중 합 1)
    float4 gFxGlow;       // 플레어 때 빛 고리 둘레가 밝아지는 빛 rgb (0 이면 없음), a: 그림 크기 비율
};

// 우주 배경 위 '블랙홀 주변 은은한 빛' (C++ 의 BackgroundConstants 와 같아야 함)
// 언어 색이 바뀌어도 배경 그림을 다시 만들지 않게, 빛은 여기서 계산해서 더함
cbuffer BackgroundCB : register(b1) {
    float4 gTint;         // 빛 색 rgb (팔레트를 섞은 한 가지 색)
    uint   gSpotCount;    // 블랙홀 수
    uint   gBandCount;    // 은하수 띠 수 (모니터마다 하나, 0 이면 없음)
    uint2  gBgPad;
    float4 gSpots[8];     // 중심 x, y (그림판 좌표), 1/(그림자 반지름×3.2), -
    float4 gBands[4];     // 은하수 띠: 왼쪽 위 끝 x, y (그림판 좌표), 길이 방향 cos, sin (비스듬한 띠)
    int4   gBandRow[4];   // x: 띠 그림이 gBandTex 의 몇 번째 줄부터인지, y: 길이, z: 두께
    int4   gBandClip[4];  // 띠를 그릴 수 있는 곳 (그림판 좌표 왼쪽, 위, 오른쪽, 아래. 오른쪽·아래 미포함): 자기 모니터
    float4 gLensHoles[8]; // 화면 전체 렌즈 (아인슈타인 고리): 블랙홀 중심 x, y (픽셀 번호), 1/(충돌 변수 1 의 px), w > 0 이면 켜짐
    int4   gHoleArea[8];  // 블랙홀마다 자기 모니터 (그림판 좌표 왼쪽, 위, 오른쪽, 아래. 오른쪽·아래 미포함)
};

Texture2D<float4> gBackground : register(t4);   // 빛을 뺀 우주 배경 (그림판 전체, 8비트)
Texture2D<float4> gBandTex : register(t6);      // 은하수 띠의 멈춰 있는 부분 (띠들을 위아래로 이어 붙임, 배경에 더할 빛)
Texture2D<float> gLensTable : register(t8);     // 화면 전체 렌즈 표: u = B_CRIT / b (0~1 고르게) → D·α(b)/b (physics/sky_lens)

static const float B_CRIT = 2.598076211;        // 그림자 반지름 (슈바르츠실트 반지름 단위, constants.h)

// 픽셀 p 가 블랙홀 k 의 모니터 안인지 (렌즈·주변 빛은 자기 모니터의 블랙홀 것만)
bool InHoleArea(uint k, float2 p) {
    int4 A = gHoleArea[k];
    return p.x >= A.x && p.y >= A.y && p.x < A.z && p.y < A.w;
}

float SpotGlow(float2 p) {
    float g = 0;
    for (uint k = 0; k < gSpotCount; ++k) {
        if (!InHoleArea(k, p)) continue;
        float dm = length(p - gSpots[k].xy) * gSpots[k].z;
        g = max(g, exp(-dm * dm) * 0.11);
    }
    return g;
}

// 띠 자기 좌표 l (px) 의 띠 그림 (이웃 네 칸을 섞어서: 돌려 놓아도 별이 계단지지 않게. 돌리지 않은 띠는 칸 가운데라 그대로)
float3 BandSample(float2 l, int4 R) {
    float2 p = l - 0.5;
    float2 fl = floor(p);
    float2 f = p - fl;
    int2 a = clamp(int2(fl), 0, R.yz - 1), b = clamp(int2(fl) + 1, 0, R.yz - 1);
    a.y += R.x;
    b.y += R.x;
    float3 c00 = gBandTex.Load(int3(a.x, a.y, 0)).rgb, c10 = gBandTex.Load(int3(b.x, a.y, 0)).rgb;
    float3 c01 = gBandTex.Load(int3(a.x, b.y, 0)).rgb, c11 = gBandTex.Load(int3(b.x, b.y, 0)).rgb;
    return lerp(lerp(c00, c10, f.x), lerp(c01, c11, f.x), f.y);
}

// 그림판 픽셀 하나의 배경색 (빛 빼고, 밖이면 검정)
float3 SpaceRaw(int2 o, uint2 dims) {
    if (o.x < 0 || o.y < 0 || o.x >= (int)dims.x || o.y >= (int)dims.y) return 0;
    float3 c = gBackground.Load(int3(o, 0)).rgb;
    for (uint k = 0; k < gBandCount; ++k) {   // 은하수 띠 (블랙홀 렌즈에 비친 모습도 같이 휘게 배경에 섞음)
        float4 B = gBands[k];
        int4 R = gBandRow[k];
        int4 C = gBandClip[k];
        if (o.x < C.x || o.y < C.y || o.x >= C.z || o.y >= C.w) continue;   // 다른 모니터
        float2 d = float2(o) + 0.5 - B.xy;
        float2 l = float2(dot(d, B.zw), dot(d, float2(-B.w, B.z)));
        if (all(l >= 0) && l.x < R.y && l.y < R.z) c += BandSample(l, R);
    }
    return c;
}

// 화면 전체 렌즈: 보이는 자리 b → 원래 하늘 자리 비율 (b − D·α)/b
float LensRatio(float b) {
    uint n, hgt;
    gLensTable.GetDimensions(n, hgt);
    float x = saturate(B_CRIT / b) * (n - 1);
    int i = min((int)x, (int)n - 2);
    float f = x - i;
    return 1 - lerp(gLensTable.Load(int3(i, 0, 0)), gLensTable.Load(int3(i + 1, 0, 0)), f);
}

// 그림판 실수 좌표 s 의 배경 (빛 빼고, 이웃 네 칸 섞기, 밖이면 검정)
float3 SpaceRawAt(float2 s, uint2 dims) {
    int2 o = (int2)floor(s);
    float2 f = s - o;
    float3 c00 = SpaceRaw(o, dims), c10 = SpaceRaw(o + int2(1, 0), dims);
    float3 c01 = SpaceRaw(o + int2(0, 1), dims), c11 = SpaceRaw(o + int2(1, 1), dims);
    return lerp(lerp(c00, c10, f.x), lerp(c01, c11, f.x), f.y);
}

// 렌즈를 지나 보이는 배경 (빛 빼고). 렌즈가 꺼져 있으면 SpaceRaw 그대로
float3 SpaceLensed(int2 o, uint2 dims) {
    if (gLensHoles[0].w <= 0) return SpaceRaw(o, dims);
    float4 L = gLensHoles[0];   // 이 픽셀이 있는 모니터의 블랙홀 (모니터마다 하나. 겹치면 가장 가까운 것)
    float best = 1e30;
    for (uint k = 0; k < gSpotCount; ++k) {
        float d = length(float2(o) - gLensHoles[k].xy);
        if (gLensHoles[k].w > 0 && InHoleArea(k, float2(o)) && d < best) {
            best = d;
            L = gLensHoles[k];
        }
    }
    float2 d = float2(o) - L.xy;
    float b = length(d) * L.z;
    if (b <= B_CRIT * 1.01) return 0;   // 그림자 안 (블랙홀 그림이 덮음)
    return SpaceRawAt(L.xy + d * LensRatio(b), dims);
}

uint2 SpaceSize() {
    uint cw, ch;
    gBackground.GetDimensions(cw, ch);
    return uint2(cw, ch);
}

// 그림판 픽셀 하나의 배경색 (빛 포함)
float3 SpaceAt(int2 o) {
    uint2 dims = SpaceSize();
    if (o.x < 0 || o.y < 0 || o.x >= (int)dims.x || o.y >= (int)dims.y) return 0;
    return saturate(SpaceLensed(o, dims) + SpotGlow(float2(o)) * gTint.rgb);
}
