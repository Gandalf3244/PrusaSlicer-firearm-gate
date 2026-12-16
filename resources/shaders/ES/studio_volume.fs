#version 100

precision highp float;

uniform vec4 uniform_color;
uniform float falloff;   // mm of height over which the shadow / reflection fades
uniform int mode;

varying float height;
varying float light;

void main()
{
    if (height < -0.01)
        discard;   // sunk below the bed: no shadow, no reflection
    float f = exp(-max(height, 0.0) / falloff);
    gl_FragColor = (mode == 0) ? vec4(f, f, f, 1.0) : vec4(uniform_color.rgb * light * f, 1.0);
}
