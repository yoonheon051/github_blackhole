// 정점 버퍼 없이 뷰포트를 꽉 채우는 삼각형 하나 (정점 3개)
#include "common.hlsli"

VSOut VSMain(uint id : SV_VertexID) {
    float2 uv = float2((id << 1) & 2, id & 2);   // (0,0) (2,0) (0,2)
    VSOut o;
    o.pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
    o.uv = uv;
    return o;
}
