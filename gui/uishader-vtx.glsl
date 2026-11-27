#version 330 core

// 1. Static Buffer: The 1x1 unit quad vertices (Divisor = 0)
layout (location = 0) in vec2 quad_vtx; 

// 2. Instance Buffer: Per-element data (Divisor = 1)
layout (location = 1) in vec4 region_instance;   // [x, y, w, h] in pixels
layout (location = 2) in vec4 region_color;  // [r, g, b, a]
layout (location = 3) in float zorder; 
layout (location = 4) in vec4 uv_rect; // [x, y, w, h] in pixels
layout (location = 5) in float is_text; 
layout (location = 6) in float corner_radius; 
layout (location = 7) in float has_texture;
layout (location = 8) in float image_texture_idx;

uniform mat4 projection;

out vec4 v_Color;
out vec2 v_UV;
out float v_is_text;
out vec2 v_quad_coord;
out float v_corner_radius;
out float v_has_texture;
out float v_image_texture_idx;

void main()
{
    v_image_texture_idx = image_texture_idx;
    v_Color = region_color;
    v_is_text = is_text;
    v_quad_coord = quad_vtx;
    v_corner_radius = corner_radius;
    v_has_texture = has_texture;
    v_UV = uv_rect.xy + (quad_vtx * uv_rect.zw);

    vec2 pixel_pos = region_instance.xy + (quad_vtx * region_instance.zw);

    // We set Z to 0.0 or a specific layer if you use a depth buffer
    gl_Position = projection * vec4(pixel_pos, zorder, 1.0);
}
