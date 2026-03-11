#version 330 core

out vec2 TexCoord;

void main()
{
    float x = float(((gl_VertexID & 1) << 1) - 1);
    float y = float(((gl_VertexID & 2)) - 1);
    
    vec2 pos = vec2(x, y);
    TexCoord = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}