#version 100

precision highp float;

// Blended with (GL_ONE, GL_SRC_ALPHA): bed * (1 - shadow) + reflection.
uniform sampler2D shadow_tex;
uniform sampler2D reflection_tex;
uniform vec4 shadow_box;        // xy: world min of the mask, zw: 1 / its world size
uniform vec2 shadow_step;       // uv between blur taps
uniform vec2 viewport;          // frame size, px
uniform float shadow_strength;
uniform float reflection_strength;

varying vec2 world_xy;

void main()
{
    vec2 uv = (world_xy - shadow_box.xy) * shadow_box.zw;
    float s = 0.0;
    float wsum = 0.0;
    for (int i = -3; i <= 3; ++i) {
        for (int j = -3; j <= 3; ++j) {
            float w = exp(-float(i * i + j * j) / 5.0);
            s += w * texture2D(shadow_tex, uv + vec2(float(i), float(j)) * shadow_step).r;
            wsum += w;
        }
    }
    s /= wsum;
    vec3 r = texture2D(reflection_tex, gl_FragCoord.xy / viewport).rgb;
    gl_FragColor = vec4(r * reflection_strength, 1.0 - s * shadow_strength);
}
