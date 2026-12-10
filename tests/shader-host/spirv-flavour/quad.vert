#version 450

// Full-screen quad from two explicit attributes. Valid for both SPIR-V flavours:
// it uses no gl_VertexIndex and no plain uniforms.
layout(location = 0) in vec2 a_pos;

void main()
{
    gl_Position = vec4(a_pos, 0.0, 1.0);
}
