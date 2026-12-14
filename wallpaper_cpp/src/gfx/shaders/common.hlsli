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
    uint   gBlackBg;      // 1 이면 배경 대신 검정 (비교용 스냅숏)
    float4 gPalette[8];   // 언어 색 rgb + 비중 a (비중 합 1)
    float4 gFxGlow;       // 플레어 때 빛 고리 둘레가 밝아지는 빛 rgb (0 이면 없음), a: 그림 크기 비율
};

// 우주 배경 위 '블랙홀 주변 은은한 빛' (C++ 의 BackgroundConstants 와 같아야 함)
// 언어 색이 바뀌어도 배경 그림을 다시 만들지 않게, 빛은 여기서 계산해서 더함 (render.py make_space_background 의 glow)
cbuffer BackgroundCB : register(b1) {
    float4 gTint;         // 빛 색 rgb (팔레트를 섞은 한 가지 색)
    uint   gSpotCount;    // 블랙홀 수
    uint   gBandCount;    // 은하수 띠 수 (모니터마다 하나, 0 이면 없음)
    uint2  gBgPad;
    float4 gSpots[8];     // 중심 x, y (그림판 좌표), 1/(그림자 반지름×3.2), -
    float4 gBands[4];     // 은하수 띠: 왼쪽 위 끝 x, y (그림판 좌표), 길이 방향 cos, sin (비스듬한 띠)
    int4   gBandRow[4];   // x: 띠 그림이 gBandTex 의 몇 번째 줄부터인지, y: 길이, z: 두께
};

Texture2D<float4> gBackground : register(t4);   // 빛을 뺀 우주 배경 (그림판 전체, 8비트)
Texture2D<float4> gBandTex : register(t6);      // 은하수 띠의 멈춰 있는 부분 (띠들을 위아래로 이어 붙임, 배경에 더할 빛)

float SpotGlow(float2 p) {
    float g = 0;
    for (uint k = 0; k < gSpotCount; ++k) {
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
        float2 d = float2(o) + 0.5 - B.xy;
        float2 l = float2(dot(d, B.zw), dot(d, float2(-B.w, B.z)));
        if (all(l >= 0) && l.x < R.y && l.y < R.z) c += BandSample(l, R);
    }
    return c;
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
    return saturate(SpaceRaw(o, dims) + SpotGlow(float2(o)) * gTint.rgb);
}
