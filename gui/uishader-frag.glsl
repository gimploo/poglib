#version 460 core

out vec4 FragColor;
in vec4 v_Color;
in vec2 v_UV;
in float v_is_text;
in vec2 v_quad_coord;
in float v_corner_radius;
in float v_has_texture;
in float v_image_texture_idx;

layout(binding = 0) uniform sampler2D fontTexture;
layout(binding = 1) uniform sampler2DArray textures;


void main()
{
    if (v_is_text > 0.5) {

        FragColor = v_Color * texture(fontTexture, v_UV).r;

    } else if (v_has_texture > 0.5) {

        FragColor = vec4(texture(textures, vec3(vec2(v_UV.x, 1 - v_UV.y), v_image_texture_idx), 1.0).rrr, 1.0);

    } else {

        FragColor = v_Color;

    }
}
