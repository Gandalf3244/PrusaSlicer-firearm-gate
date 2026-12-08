#version 140

// Blender-style selection outline: pixels just outside the mask of the selected parts.
uniform sampler2D mask_tex;
uniform vec2 texel;
uniform vec4 outline_color;

in vec2 tex_coord;

out vec4 out_color;

void main()
{
    if (texture(mask_tex, tex_coord).r > 0.5)
        discard;
    float m = 0.0;
    for (int i = 0; i < 16; ++i) {
        float a = 6.2831853 * float(i) / 16.0;
        vec2 d = vec2(cos(a), sin(a)) * texel;
        m = max(m, texture(mask_tex, tex_coord + d).r);
        m = max(m, 0.85 * texture(mask_tex, tex_coord + 2.0 * d).r);
    }
    if (m < 0.02)
        discard;
    out_color = vec4(outline_color.rgb, outline_color.a * m);
}
