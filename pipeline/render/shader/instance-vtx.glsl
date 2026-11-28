#version 430 core

struct renderinstance_t {
    vec4 uv;
    vec4 color;
    vec4 translation;
    vec4 rotation;
    vec4 scale;
};

layout (location = 0) in vec3 v_vtx; 
layout (location = 1) in vec3 v_normal; 
layout (location = 2) in vec2 v_uv; 

layout(std430, binding = 0) buffer InstanceBuffer {
    renderinstance_t instances[];
};

uniform mat4 projection;
uniform mat4 view;
//uniform mat4 shadowmap_matrices[3];

out vec4 color;
out vec2 uv;
out vec3 normal;
out vec3 FragPos;
//out vec4 lightspace_position;

void main()
{
    renderinstance_t data = instances[gl_InstanceID];


    uv = data.uv.xy + (v_uv * data.uv.zw);
    color = data.color;

    vec4 q = data.rotation;
    float tx = 2.0 * q.x, ty = 2.0 * q.y, tz = 2.0 * q.z;
    float twx = tx * q.w, twy = ty * q.w, twz = tz * q.w;
    float txx = tx * q.x, txy = ty * q.x, txz = tz * q.x;
    float tyy = ty * q.y, tyz = tz * q.y, tzz = tz * q.z;

    mat3 rot = mat3(
        1.0 - (tyy + tzz),      txy + twz,              txz - twy,
        txy - twz,              1.0 - (txx + tzz),      tyz + twx,
        txz + twy,              tyz - twx,              1.0 - (txx + tyy)
    );

    vec3 transformed_pos = (rot * (v_vtx * data.scale.xyz)) + data.translation.xyz;
    FragPos = transformed_pos;
    normal = v_normal;
    //int shadowmap_idx = 0;
    //lightspace_position = shadowmap_matrices[shadowmap_idx] * vec4(v_vtx, 1.0);
    gl_Position = projection * view * vec4(transformed_pos, 1.0);
}
