#pragma once
#include "poglib/gfx/gl/objects.h"
#include <poglib/basic.h>
#include <poglib/gfx/gl/framebuffer.h>
#include <poglib/gfx/gl/shader.h>


/*==============================
 ECS RENDER ////////////////// 
=============================*/

typedef struct ecs_render_resouce_t ecs_render_resouce_t;
struct ecs_render_resouce_t {
    u32 screen_width, screen_height;
    glframebuffer_t hdr_fbo;
};


/*===============================================================================
 POST PROCESS - BLOOM ///////////////////////////////////////////////////////////
================================================================================*/

typedef struct ecs_postprocess_vfx_bloom_t ecs_postprocess_vfx_bloom_t;
struct ecs_postprocess_vfx_bloom_t {
    glshader_t bloom_shader;
    struct {
        u32 fbos[2];
        u32 color_attachments[2]; 
    } doublebuffer;
    struct {
        vao_t vao;
        ebo_t ebo;
    } internal;
};


