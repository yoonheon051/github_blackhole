// 미리 만들어 둔 우주 배경에 블랙홀 주변 빛을 더해서 그림 (gfx/shaders/background.hlsl)
out vec4 fragColor;
void main() {
    fragColor = vec4(SpaceAt(CanvasPixel()), 1.0);
}
