in vec2 vD;
in vec3 vCol;
out vec4 fragColor;
void main() {
    fragColor = vec4(vCol * exp(-0.5 * dot(vD, vD)), 0.0);
}
