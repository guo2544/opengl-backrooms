#version 330 core
out vec2 vUV;

void main()
{
    // 不依赖顶点缓冲:用 gl_VertexID 直接生成覆盖屏幕的大三角形
    vec2 pos = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUV = pos;
    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
