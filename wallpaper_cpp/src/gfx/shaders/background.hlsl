// 미리 만들어 둔 우주 배경에 블랙홀 주변 빛을 더해서 그림 (픽셀 1:1)
#include "common.hlsli"

float4 PSMain(VSOut i) : SV_Target {
    return float4(SpaceAt(int2(i.pos.xy)), 1);
}
