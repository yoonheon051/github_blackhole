// 은하수 띠의 움직이는 빛 (유성·초신성·혜성·행성·위성). 픽셀 셰이더는 fx.hlsl 의 PSMain 을 같이 씀
// 뷰포트 = 띠 사각형 + 그 위 띠 높이만큼. 좌표·퍼짐은 띠 높이 단위 (x: 왼쪽 끝부터, y: 띠 위 끝부터, 위쪽은 음수)
struct Splat {
    float2 pos;
    float  sigma;
    float  amp;
    float3 color;
    float  pad;
};
StructuredBuffer<Splat> gBandSplats : register(t7);

cbuffer BandCB : register(b2) {
    float2 gViewSize;   // 그리는 곳(띠 + 그 위 띠 높이만큼) 너비, 높이 (px)
    float  gBandH;      // 띠 높이 (px)
    float  gTopOff;     // 그리는 곳 위 끝에서 띠 위 끝까지 (px)
    uint   gFirst;      // 이 띠의 빛 점이 버퍼 몇 번째부터인지
    uint3  gBandPad;
};

struct FxOut {   // fx.hlsl 과 같은 모양 (픽셀 셰이더를 같이 씀)
    float4 pos : SV_Position;
    float2 d   : TEXCOORD0;
    float3 col : COLOR0;
};

static const float REACH = 3.0;

FxOut VSMain(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    Splat s = gBandSplats[gFirst + iid];
    float2 corner = float2((vid & 1) ? 1 : -1, (vid & 2) ? 1 : -1);
    float h = gBandH;
    float2 X = s.pos * h + float2(0, gTopOff) + corner * (REACH * s.sigma * h);
    FxOut o;
    o.pos = float4(X.x / gViewSize.x * 2 - 1, 1 - X.y / gViewSize.y * 2, 0, 1);
    o.d = corner * REACH;
    // 그리는 곳 위아래 끝에 가까운 빛은 흐리게 (네모로 잘려 보이지 않게)
    float edge = saturate((1.0 - s.pos.y) / 0.2) * saturate((s.pos.y * h + gTopOff) / (0.3 * h));
    o.col = s.color * s.amp * edge;
    return o;
}
