#version 140

// Liquid Glass: a quad covering one glass shape (plus its shadow), in NDC.
uniform vec4 ndc_rect;

in vec3 v_position;
in vec2 v_tex_coord;

void main()
{
    gl_Position = vec4(mix(ndc_rect.xy, ndc_rect.zw, v_tex_coord), 0.0, 1.0);
}
