#version 100

precision highp float;

// Liquid Glass (after Apple's material): squircle bezel (y = (1 - (1 - t)^4)^(1/4)), refraction by
// Snell's law (n = 1.5) of a ray looking straight down, slight dispersion, light frost, Blinn-Phong
// specular and fresnel rim lit from the upper left, an SDF drop shadow. Optional tint (filled
// controls), touch glow and two travelling ripples (bubbles). Pixel coordinates, y up.
uniform sampler2D scene_tex;
uniform vec2 viewport;
uniform vec4 box;      // centre xy, half size zw (px)
uniform vec4 par;      // corner radius, bezel width, thickness, shadow strength
uniform vec4 deform;   // inverse deformation m00 m01 m10 m11
uniform vec4 tint;     // rgb, amount
uniform vec4 glow;     // x, y, age (s), strength
uniform vec4 ripple0;  // x, y, age (s), amplitude
uniform vec4 ripple1;
uniform vec2 light;    // towards the light, y up

float sd_box(vec2 p, vec2 b, float r)
{
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

float sd_shape(vec2 p)
{
    vec2 l = mat2(deform.x, deform.z, deform.y, deform.w) * (p - box.xy);
    float det = abs(deform.x * deform.w - deform.y * deform.z);
    return sd_box(l, box.zw, par.x) / sqrt(max(det, 1e-4));
}

float wave(vec2 p, vec4 r)
{
    if (r.w <= 0.0)
        return 0.0;
    float f = distance(p, r.xy) - 75.0 * r.z;
    return r.w * 3.2 * exp(-2.1 * r.z) * sin(0.42 * f) * exp(-f * f / 260.0);
}

vec3 tap(vec2 q)
{
    return texture2D(scene_tex, q / viewport).rgb;
}

vec3 frost(vec2 q)
{
    vec3 s = tap(q) * 0.28;
    s += (tap(q + vec2(1.6, 0.0)) + tap(q - vec2(1.6, 0.0)) + tap(q + vec2(0.0, 1.6)) + tap(q - vec2(0.0, 1.6))) * 0.12;
    s += (tap(q + vec2(1.1, 1.1)) + tap(q - vec2(1.1, 1.1)) + tap(q + vec2(1.1, -1.1)) + tap(q - vec2(1.1, -1.1))) * 0.06;
    return s;
}

void main()
{
    vec2 p = gl_FragCoord.xy;
    float d = sd_shape(p);
    float sd_sh = sd_shape(p + vec2(0.0, 5.0 + par.z * 0.3));
    float shadow = par.w * (0.26 + 0.008 * par.z) * (1.0 - smoothstep(-6.0, 12.0 + par.z * 0.9, sd_sh));
    if (d > 1.0) {
        if (shadow < 0.003)
            discard;
        gl_FragColor = vec4(0.0, 0.0, 0.0, shadow);
        return;
    }

    float e = -d;
    vec2 o = vec2(sd_shape(p + vec2(0.5, 0.0)) - sd_shape(p - vec2(0.5, 0.0)), sd_shape(p + vec2(0.0, 0.5)) - sd_shape(p - vec2(0.0, 0.5)));
    o = o / max(length(o), 1e-5);
    float t = clamp(e / max(par.y, 1.0), 0.0, 1.0);
    float u = 1.0 - t;
    float slope = t >= 1.0 ? 0.0 : min(pow(u, 3.0) * pow(max(1.0 - pow(u, 4.0), 1e-4), -0.75) * par.z / max(par.y, 1.0), 6.0);
    vec2 g = o * slope;
    float h0 = wave(p, ripple0) + wave(p, ripple1);
    g += vec2(wave(p + vec2(1.0, 0.0), ripple0) + wave(p + vec2(1.0, 0.0), ripple1) - h0,
              wave(p + vec2(0.0, 1.0), ripple0) + wave(p + vec2(0.0, 1.0), ripple1) - h0) * 1.2;
    float sl = length(g);
    float thi = atan(sl);
    float tht = asin(sin(thi) / 1.5);
    float disp = par.z * 1.8 * tan(thi - tht);
    vec2 dir = sl > 1e-5 ? g / sl : vec2(0.0);
    vec2 sp = p - dir * disp;
    vec3 c = vec3(frost(sp - dir * disp * 0.06).r, frost(sp).g, frost(sp + dir * disp * 0.06).b);
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(lum), c, 1.45);
    c = c * 0.9 + 0.07;
    c = mix(c, tint.rgb * (0.62 + 0.8 * lum), tint.a);
    c += 0.045 * clamp((p.y - (box.y - box.w)) / max(2.0 * box.w, 1.0), 0.0, 1.0);
    vec3 n = normalize(vec3(g, 1.0));
    vec3 L = normalize(vec3(light, 0.62));
    vec3 L2 = normalize(vec3(-light, 0.62));
    float spec = pow(max(dot(n, normalize(L + vec3(0.0, 0.0, 1.0))), 0.0), 80.0) * 1.15
               + pow(max(dot(n, normalize(L2 + vec3(0.0, 0.0, 1.0))), 0.0), 80.0) * 0.45;
    float fres = pow(1.0 - n.z, 2.2) * 0.32;
    float edge = (1.0 - smoothstep(0.0, 1.5, abs(e - 0.8))) * (0.16 + 0.32 * max(dot(o, light), 0.0));
    c += (1.0 - c) * clamp(spec + fres + edge, 0.0, 1.0);
    if (glow.w > 0.0) {
        float rad = 10.0 + 240.0 * glow.z;
        float gd = distance(p, glow.xy);
        c += vec3(1.0) * glow.w * exp(-2.6 * glow.z) * 0.32 * exp(-gd * gd / (rad * rad));
    }
    float a = clamp(0.5 - d, 0.0, 1.0);
    float alpha = a + (1.0 - a) * shadow;
    gl_FragColor = vec4(clamp(c, 0.0, 1.0) * a / max(alpha, 1e-4), alpha);
}
