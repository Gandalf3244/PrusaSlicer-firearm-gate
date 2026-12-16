#version 100

precision highp float;

uniform vec4 glow_color;
uniform float scan_z;          // world height of the band's centre
uniform float band_width;      // mm
uniform float band_strength;   // 0: no band
uniform float tint;            // glow over the whole part
uniform float rim_strength;    // glow at the silhouette
uniform float cover;           // how much of the part's own colour the glow replaces (0: light only added)

varying float world_z;
varying float facing;

void main()
{
    float d = (world_z - scan_z) / band_width;
    float band = band_strength * exp(-2.0 * d * d);
    float core = band_strength * exp(-60.0 * d * d);
    // faint scan lines over the whole part while it is scanned
    float lines = band_strength * 0.035 * pow(0.5 + 0.5 * cos(world_z * 6.2831853 / 0.8), 16.0);
    float rim = rim_strength * pow(1.0 - facing, 2.5);
    vec3 c = glow_color.rgb * (band + lines + tint + rim) + vec3(0.55 * core);
    gl_FragColor = vec4(c, cover);   // blended (GL_ONE, GL_ONE_MINUS_SRC_ALPHA)
}
