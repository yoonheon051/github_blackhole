// 정점 버퍼 없이 뷰포트를 꽉 채우는 삼각형 하나 (gfx/shaders/fullscreen.hlsl)
void main() {
    vec2 uv = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));   // (0,0) (2,0) (0,2)
    gl_Position = vec4(uv * vec2(2.0, -2.0) + vec2(-1.0, 1.0), 0.0, 1.0);
}
