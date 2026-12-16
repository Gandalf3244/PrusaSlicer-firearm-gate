#version 100

precision highp float;

// Studio lighting: the parts drawn for the bed effects.
//   mode 0: top-down shadow mask (projection_matrix maps the bed's xy box to the frame); the
//           shadow leans away from the light the higher a part is;
//   mode 1: the parts mirrored under the bed (view_model_matrix = view * mirror * world).
uniform mat4 view_model_matrix;
uniform mat4 projection_matrix;
uniform mat4 world_matrix;
uniform vec2 shadow_lean;
uniform int mode;

attribute vec3 v_position;
attribute vec3 v_normal;

varying float height;
varying float light;

void main()
{
    vec4 world = world_matrix * vec4(v_position, 1.0);
    height = world.z;
    vec3 n = normalize((world_matrix * vec4(v_normal, 0.0)).xyz);
    if (mode == 1)
        n.z = -n.z;   // the mirrored part is lit from above like the part itself
    light = 0.32 + 0.68 * max(dot(n, vec3(-0.4575, 0.4575, 0.7625)), 0.0);
    if (mode == 0)
        gl_Position = projection_matrix * vec4(world.xy + shadow_lean * max(world.z, 0.0), 0.0, 1.0);
    else
        gl_Position = projection_matrix * view_model_matrix * vec4(v_position, 1.0);
}
