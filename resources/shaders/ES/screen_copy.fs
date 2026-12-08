#version 100

precision highp float;

uniform sampler2D screen_tex;

varying vec2 tex_coord;


void main()
{
    gl_FragColor = vec4(texture2D(screen_tex, tex_coord).rgb, 1.0);
}
