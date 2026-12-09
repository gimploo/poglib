#pragma once
#include "./systems/postprocess/bloom.h"

/*===============================================================================
 POST PROCESS ///////////////////////////////////////////////////////////////////
================================================================================*/

typedef struct ecs_postprocess_systems_t ecs_postprocess_systems_t;
struct ecs_postprocess_systems_t {

    ecs_postprocess_vfx_bloom_t bloom;

    //TODO: MSAA
    //TODO: SSAO
};


ecs_postprocess_systems_t ecs_postprocess_systems_init(
    arena_t *const arena, const u32 screen_width, const u32 screen_height
) {
    return (ecs_postprocess_systems_t) {
        .bloom = ecs_postprocess_vfx_bloom_init(arena, screen_width, screen_height),
    };
}

void ecs_postprocess_systems_on_screen_dimension_change(ecs_postprocess_systems_t *const self, const u32 screen_width, const u32 screen_height)
{
    ecs_postprocess_vfx_bloom_on_screen_change(&self->bloom, screen_width, screen_height);
}


void ecs_postprocess_sytems_update(ecs_postprocess_systems_t *const self, const ecs_render_resouce_t *render_resource)
{
    ecs_postprocess_vfx_bloom_update(
        &self->bloom, 
        render_resource
    );
}

void ecs_postprocess_sytems_destroy(ecs_postprocess_systems_t *const self)
{
    ecs_postprocess_vfx_bloom_destroy(&self->bloom);
}
