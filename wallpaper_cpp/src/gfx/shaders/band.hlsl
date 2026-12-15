// 은하수 띠의 움직이는 빛 (유성·초신성·혜성·행성). 픽셀 셰이더는 fx.hlsl 의 PSMain 을 같이 씀
// 뷰포트 = 이 띠의 모니터 (옆 모니터로 넘어가는 빛은 잘림). 좌표·퍼짐은 움직이는 빛 단위 (띠 자기 좌표, x: 왼쪽 끝부터, y: 띠 위 끝부터, 위쪽은 음수)
// 띠 자기 좌표 → 뷰포트: 왼쪽 위 끝 + x·길이 방향 + y·두께 방향 (비스듬한 띠도 같은 식)
struct Splat {
    float2 pos;
    float  sigma;
    float  amp;
    float3 color;
    float  pad;
};
StructuredBuffer<Splat> gBandSplats : register(t7);

cbuffer BandCB : register(b2) {
    float2 gViewSize;   // 뷰포트 너비, 높이 (px)
    float  gUnit;       // 움직이는 빛 단위 (px)
    float  gBandHU;     // 띠 두께 (움직이는 빛 단위)
    float2 gOrigin;     // 띠 왼쪽 위 끝 (뷰포트 왼쪽 위 기준)
    float2 gAxis;       // 길이 방향 cos, sin
    uint   gFirst;      // 이 띠의 빛 점이 버퍼 몇 번째부터인지
    uint3  gBandPad;
};
static const float ABOVE = 1.0;   // galaxy_band.h 의 kBandFxAbove

struct FxOut {   // fx.hlsl 과 같은 모양 (픽셀 셰이더를 같이 씀)
    float4 pos : SV_Position;
    float2 d   : TEXCOORD0;
    float3 col : COLOR0;
};

static const float REACH = 3.0;

FxOut VSMain(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    Splat s = gBandSplats[gFirst + iid];
    float2 corner = float2((vid & 1) ? 1 : -1, (vid & 2) ? 1 : -1);
    float2 L = s.pos * gUnit;
    float2 X = gOrigin + L.x * gAxis + L.y * float2(-gAxis.y, gAxis.x) + corner * (REACH * s.sigma * gUnit);
    FxOut o;
    o.pos = float4(X.x / gViewSize.x * 2 - 1, 1 - X.y / gViewSize.y * 2, 0, 1);
    o.d = corner * REACH;
    // 띠 아래 끝·띠 위로 그리는 곳 끝에 가까운 빛은 흐리게
    float edge = saturate((gBandHU - s.pos.y) / 0.2) * saturate((s.pos.y + ABOVE) / 0.3);
    o.col = s.color * s.amp * edge;
    return o;
}
