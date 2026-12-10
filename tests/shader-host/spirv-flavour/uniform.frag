#version 450

// Plain uniform in a fragment shader, which is what Kodi uses.
uniform sampler2D m_samp0;
uniform vec4 m_unicol;

layout(location = 0) in vec2 v_tex;
layout(location = 0) out vec4 colour;

void main()
{
    colour = texture(m_samp0, v_tex) * m_unicol;
}
