// 깃허브 사건 효과의 빛 점 (effects.py _splat 을 GPU 로)
// 점 하나 = 가우스 하나. 점마다 3σ 크기의 작은 사각형을 그리고 '더하기' 블렌딩으로 블랙홀 그림 위에 얹음.
// 뷰포트는 블랙홀 정사각형 그대로라서 그림 밖으로 나간 빛은 저절로 잘림 (Python 도 그림 칸 안만 더함)
#include "common.hlsli"

struct Splat {
    float2 pos;     // 그림 좌표 (-1 ~ 1). 픽셀 = c + pos·c
    float  sigma;   // 그림 좌표 단위 퍼짐
    float  amp;
    float3 color;
    float  pad;
};
StructuredBuffer<Splat> gSplats : register(t5);

struct FxOut {
    float4 pos : SV_Position;
    float2 d   : TEXCOORD0;   // 중심에서 떨어진 거리 (σ 단위)
    float3 col : COLOR0;
};

static const float REACH = 3.0;   // 3σ 밖은 그리지 않음 (effects.py 도 3σ 칸 안만 계산)

FxOut VSMain(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    Splat s = gSplats[iid];
    float2 corner = float2((vid & 1) ? 1 : -1, (vid & 2) ? 1 : -1);   // 삼각형 띠 4점
    float n = (float)gSize;
    float c = (n - 1) * 0.5;
    float2 X = c + s.pos * c + corner * (REACH * s.sigma * c);        // 픽셀 번호 좌표 (픽셀 k 의 가운데 = k)
    FxOut o;
    o.pos = float4((X.x + 0.5) / n * 2 - 1, 1 - (X.y + 0.5) / n * 2, 0, 1);
    o.d = corner * REACH;
    o.col = s.color * s.amp;
    return o;
}

float4 PSMain(FxOut i) : SV_Target {
    return float4(i.col * exp(-0.5 * dot(i.d, i.d)), 0);
}
