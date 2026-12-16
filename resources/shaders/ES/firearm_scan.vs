#version 100

precision highp float;

// Firearm-check scan: light added over a part while it is checked (a band sweeping up and down
// its height), when it passes (a green flash) or when it is refused (a red glow).
uniform mat4 view_model_matrix;
uniform mat4 projection_matrix;
uniform mat3 view_normal_matrix;
uniform mat4 world_matrix;

attribute vec3 v_position;
attribute vec3 v_normal;

varying float world_z;
varying float facing;

void main()
{
    vec4 p = view_model_matrix * vec4(v_position, 1.0);
    vec3 n = normalize(view_normal_matrix * v_normal);
    facing = abs(dot(n, normalize(-p.xyz)));
    world_z = (world_matrix * vec4(v_position, 1.0)).z;
    gl_Position = projection_matrix * p;
}
