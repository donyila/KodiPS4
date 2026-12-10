#version 450

// Same triangle, but with plain uniforms, which is what Kodi uses.
uniform mat4 m_matrix;
uniform float m_scale;

layout(location = 0) in vec2 a_pos;

void main()
{
    gl_Position = m_matrix * vec4(a_pos * m_scale, 0.0, 1.0);
}
