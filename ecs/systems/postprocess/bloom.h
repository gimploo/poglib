#pragma once
#include <poglib/basic.h>
#include <poglib/gfx/gl/shader.h>
#include "./../../render.h"
#include "poglib/gfx/gl/objects.h"
#include "poglib/gfx/glrenderer3d.h"

ecs_postprocess_vfx_bloom_t     ecs_postprocess_vfx_bloom_init(arena_t *arena, const u32 screen_width, const u32 screen_height);
void                            ecs_postprocess_vfx_bloom_update(ecs_postprocess_vfx_bloom_t *const self, const ecs_render_resouce_t *render_resource);
void                            ecs_postprocess_vfx_bloom_on_screen_change(ecs_postprocess_vfx_bloom_t *const self, const u32 screen_width, const u32 screen_height);
void                            ecs_postprocess_vfx_bloom_destroy(ecs_postprocess_vfx_bloom_t *const self);

#ifndef IGNORE_POST_PROCESS_BLOOM_IMPLEMENTATION

ecs_postprocess_vfx_bloom_t ecs_postprocess_vfx_bloom_init(arena_t *arena, const u32 screen_width, const u32 screen_height)
{
    u32 pingpong_fbos[2], colorbuffers[2];

    GL_CHECK(glGenFramebuffers(2, pingpong_fbos));
    GL_CHECK(glGenTextures(2, colorbuffers));
    for (u8 idx = 0; idx < 2; idx++)
    {
        GL_CHECK(glBindFramebuffer(GL_FRAMEBUFFER, pingpong_fbos[idx]));
        GL_CHECK(glBindTexture(GL_TEXTURE_2D, colorbuffers[idx]));
        GL_CHECK(glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, screen_width, screen_height, 0, GL_RGBA, GL_FLOAT, NULL));
        GL_CHECK(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
        GL_CHECK(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        GL_CHECK(glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorbuffers[idx], 0));

        ASSERT(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
        GL_CHECK(glBindFramebuffer(GL_FRAMEBUFFER, 0));
    }

    glshader_t blurshader = glshader_init(
        str(POGLIB_ROOT_DIR"/res/shaders/hdr/hdr-vert.glsl"),
        str(POGLIB_ROOT_DIR"/res/shaders/postprocess/blur-frag.glsl"),
        (gluniform_registry_t) {
            .count = 1,
            .data = {
                [0] = {
                    .name = str("horizontal"),
                    .type = GL_UNIFORM_TYPE_BOOL,

                },
            }
        },
        arena
    );

    vao_t vao = vao_init();
    vao_bind(&vao);

    vbo_t vbo = vbo_init((vbo_config_t) {
        .usage = GL_STATIC_DRAW,
        .chunks = {
            [VBO_STREAM_TYPE_GEOMETRY] = {
                .index_count = ARRAY_LEN(QUAD_IDX_BUFFER), 
                .buffer = (buffer_t) {
                    .raw_data = (u8 *)QUAD_VTX_AND_UV_BUFFER,
                    .size = sizeof(QUAD_VTX_AND_UV_BUFFER)
                }
            }
        }
    });
    vbo_bind(&vbo);

    ebo_t ebo = ebo_init(
        &vbo, 
        (u8 *)QUAD_IDX_BUFFER,
        ARRAY_LEN(QUAD_IDX_BUFFER),
        sizeof(u32)
    );
    ebo_bind(&ebo);

    vao_set_attributes(
        &vao,
        &vbo, 
        3,
        GL_FLOAT,
        false, 
        sizeof(vec3s) + sizeof(vec2s), //stride
        0, //offset
        false,
        0
    ); 

    vao_set_attributes(
        &vao,
        &vbo, 
        2,
        GL_FLOAT,
        false, 
        sizeof(vec3s) + sizeof(vec2s), //stride
        sizeof(vec3s), //offset
        false,
        0
    ); 

    vao_unbind();

    return (ecs_postprocess_vfx_bloom_t) {
        .bloom_shader = blurshader,
        .doublebuffer = {
            .fbos = { pingpong_fbos[0], pingpong_fbos[1] },
            .color_attachments = { colorbuffers[0], colorbuffers[1] },
        },
        .internal = {
            .vao = vao,
            .ebo = ebo
        }
    };
}

void ecs_postprocess_vfx_bloom_update(ecs_postprocess_vfx_bloom_t *const self, const ecs_render_resouce_t *render_resource)
{
    //FIXME: theres a bug during the blend where the ray appears in front of the player
    //when it should be infront of the player, (try looking at the beam to see the issue)

    u32 *pingpong_fbos = self->doublebuffer.fbos;
    u32 *colorbuffers = self->doublebuffer.color_attachments;

    bool horizontal = true;
    bool first_iteration = true;

    for (u8 idx = 0; idx < 10; idx++)
    {
        const u8 target_idx = horizontal ? 0 : 1;
        const u8 source_idx = horizontal ? 1 : 0;

        GL_CHECK(glBindFramebuffer(GL_FRAMEBUFFER, pingpong_fbos[target_idx]));
        vao_bind(&self->internal.vao);

        glshader_bind(&self->bloom_shader);
        glshader_upload_uniform(
            &self->bloom_shader, 
            str("horizontal"),
            (gluniform_value_t) {
                .boolean = horizontal
            }
        );

        gltexture2d_bind(
           first_iteration ? render_resource->hdr_fbo.colortextureids[1] : colorbuffers[source_idx], 
           0
       );

        vao_draw_with_ebo(&self->internal.vao, &self->internal.ebo);

        horizontal = !horizontal;
        first_iteration = false;

    }
    GL_CHECK(glBindFramebuffer(GL_FRAMEBUFFER, 0));
    vao_unbind();

}

void ecs_postprocess_vfx_bloom_destroy(ecs_postprocess_vfx_bloom_t *const self)
{
    ASSERT(self);
    const u8 count = ARRAY_LEN(self->doublebuffer.fbos);

    GL_CHECK(glDeleteTextures(count, self->doublebuffer.color_attachments));
    GL_CHECK(glDeleteFramebuffers(count, self->doublebuffer.fbos));

    glshader_destroy(&self->bloom_shader);
}

void ecs_postprocess_vfx_bloom_on_screen_change(
    ecs_postprocess_vfx_bloom_t *const self,
    const u32 screen_width, 
    const u32 screen_height
) {
    u32 pingpong_fbos[2], colorbuffers[2];

    GL_CHECK(glGenFramebuffers(2, pingpong_fbos));
    GL_CHECK(glGenTextures(2, colorbuffers));
    for (u8 idx = 0; idx < 2; idx++)
    {
        GL_CHECK(glBindFramebuffer(GL_FRAMEBUFFER, pingpong_fbos[idx]));
        GL_CHECK(glBindTexture(GL_TEXTURE_2D, colorbuffers[idx]));
        GL_CHECK(glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, screen_width, screen_height, 0, GL_RGBA, GL_FLOAT, NULL));
        GL_CHECK(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
        GL_CHECK(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        GL_CHECK(glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorbuffers[idx], 0));

        ASSERT(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
        GL_CHECK(glBindFramebuffer(GL_FRAMEBUFFER, 0));
    }

    GL_CHECK(glDeleteTextures(2, self->doublebuffer.color_attachments));
    GL_CHECK(glDeleteFramebuffers(2, self->doublebuffer.fbos));

    memcpy(self->doublebuffer.fbos, pingpong_fbos, sizeof(pingpong_fbos));
    memcpy(self->doublebuffer.color_attachments, colorbuffers, sizeof(colorbuffers));
}

#endif
