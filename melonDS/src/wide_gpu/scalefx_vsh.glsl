// ssrecomp: a full-screen triangle for the ScaleFX passes that upscale textures
// (GPU3D_WideGpu_GL.cpp). No vertex buffer: the corners come from the vertex number.

#version 140

smooth out vec2 fTexcoord;

void main()
{
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    fTexcoord = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
