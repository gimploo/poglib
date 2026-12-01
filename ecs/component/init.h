#pragma once
#include "../common.h"

void gl_directional_light_shadow_texture_init(ecs_component_directional_light_t *self)
{
    const u32 shadowmap_count = DIRECTIONAL_SHADOW_MAP_COUNT;
    u32 tex_id;
    GL_CHECK(glGenTextures(1, &tex_id));
    GL_CHECK(glBindTexture(GL_TEXTURE_2D_ARRAY, tex_id));
    GL_CHECK(glTexImage3D(
        GL_TEXTURE_2D_ARRAY, 
        0, 
        GL_DEPTH_COMPONENT24,
        SHADOW_RESOLUTION,
        SHADOW_RESOLUTION,
        shadowmap_count,
        0,
        GL_DEPTH_COMPONENT,
        GL_FLOAT,
        NULL
    ));
    GL_CHECK(glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
    GL_CHECK(glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR));

    GL_CHECK(glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE));
    GL_CHECK(glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL));

    GL_CHECK(glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER));
    GL_CHECK(glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER));
    GL_CHECK(glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, (f32[]){1.0f, 1.0f, 1.0f, 1.0f}));

    GL_CHECK(glBindTexture(GL_TEXTURE_2D_ARRAY, 0));

    self->internal.shadow_texid = tex_id;

    for (u8 idx = 0; idx < 3; idx++)
    {
        self->internal.shadowmap_matrix[idx] = MATRIX4F_IDENTITY;
    }
}
