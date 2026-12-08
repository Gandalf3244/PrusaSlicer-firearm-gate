#version 140

uniform sampler2D screen_tex;

in vec2 tex_coord;

out vec4 out_color;

void main()
{
    out_color = vec4(texture(screen_tex, tex_coord).rgb, 1.0);
}
