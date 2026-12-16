#version 140

// Studio lighting: the quad on the bed that carries the shadows and the reflection.
uniform mat4 view_model_matrix;
uniform mat4 projection_matrix;

in vec3 v_position;
out vec2 world_xy;

void main()
{
    world_xy = v_position.xy;
    gl_Position = projection_matrix * view_model_matrix * vec4(v_position, 1.0);
}
