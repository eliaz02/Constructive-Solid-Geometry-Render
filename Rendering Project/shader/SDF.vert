out vec2 vUv;

void main() {
    // Hardcoded Fullscreen Quad using gl_VertexID
    // 0: (-1, -1), 1: (1, -1), 2: (-1, 1), 3: (1, 1)
    float x = float(((gl_VertexID & 1) << 1) - 1);
    float y = float(((gl_VertexID & 2)) - 1);
    
    vec2 pos = vec2(x, y);
    vUv = pos;
    gl_Position = vec4(pos, 0.0, 1.0);
}