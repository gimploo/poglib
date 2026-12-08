#pragma once
#include "SDL2/SDL_keycode.h"
#include "poglib/application/window/sdl_window.h"
#include "poglib/ecs/common.h"
#include "poglib/ecs/component.h"
#include "poglib/ecs/component/material_uniform_resolver.h"
#include "poglib/external/cglm/struct/cam.h"
#include "poglib/gfx/gl/types.h"
#include "poglib/poggen.h"

//TODO: limit how many times this is ran, since if the scene only includes static meshes and the player
//not moving, doing this once is enough - i think.
//also due to the size limit of how much it covers it also needs to get updated too to cover areas that 
//were not covered before relative to the player position

INTERNAL f32 calculate_plane_value_for_cascade_splits_at_index(const f32 default_nearplane, const f32 default_farplane, const u8 index)
{
    const u8 CASCADE_COUNT = DIRECTIONAL_SHADOW_MAP_COUNT;
    const f32 p = (f32)index / (f32)CASCADE_COUNT;
    return glm_lerp(default_nearplane, default_farplane, p);
}

void ecs_system_directional_light(ecs_componentmanager_t *const cmp_manager, const ecs_system_ctx_t ctx)
{
    slot_t *const pool = slot_get_value(&cmp_manager->componentpool_slots, ECS_CMP_DIRECTIONAL_LIGHT_IDX);
    if (!pool->len) return;

    if (!ctx.renderqueue->buckets.len) return;

    GL_CHECK(glViewport(0, 0, SHADOW_RESOLUTION, SHADOW_RESOLUTION));
    GL_CHECK(glBindFramebuffer(GL_FRAMEBUFFER, ctx.fbo.fbo_id));

    slot_iterator(pool, iter)
    {
        ecs_component_poolentry_t *const entry = (ecs_component_poolentry_t *)iter;
        ecs_component_directional_light_t *const directional_light = (ecs_component_directional_light_t *)entry->entity_cmpdata;

        mat4s tranform_ndc2uv = glms_mat4_identity();
        tranform_ndc2uv       = glms_translate(tranform_ndc2uv, (vec3s){{0.5f, 0.5f, 0.5f}});
        tranform_ndc2uv       = glms_scale(tranform_ndc2uv, (vec3s){{0.5f, 0.5f, 0.5f}});

        vec3s sphere_centers[DIRECTIONAL_SHADOW_MAP_COUNT]  = {0};
        f32 sphere_radiuss[DIRECTIONAL_SHADOW_MAP_COUNT]    = {0};

        for (u8 sphere_idx = 0; sphere_idx < DIRECTIONAL_SHADOW_MAP_COUNT; sphere_idx++)
        {
            const f32 near_z    = 1.0f;
            const f32 far_z     = 80.0f;
            const f32 cascadesplit_near_plane   = calculate_plane_value_for_cascade_splits_at_index(near_z, far_z, sphere_idx);
            const f32 cascadesplit_far_plane    = calculate_plane_value_for_cascade_splits_at_index(near_z, far_z, sphere_idx + 1);

            const matrix4f_t cam_perspective = glms_perspective(
                glm_rad(45), 
                global_engine->handle.app->window.aspect_ratio, 
                cascadesplit_near_plane,
                cascadesplit_far_plane
            );

            const mat4s cam_view    = glcamera_getview(ctx.active_camera);
            const mat4s ndc2wp      = glms_mat4_inv(glms_mat4_mul(cam_perspective, cam_view));
            const vec4s ndc_corners[8] = {
               (vec4s) { -1,-1,-1, 1 },
               (vec4s) {  1, 1,-1, 1 },
               (vec4s) {  1,-1,-1, 1 },
               (vec4s) { -1, 1,-1, 1 },

               (vec4s) { -1,-1, 1, 1 },
               (vec4s) {  1, 1, 1, 1 },
               (vec4s) {  1,-1, 1, 1 },
               (vec4s) { -1, 1, 1, 1 },
            };

            vec4s corner_wp[8]  = {0};
            vec3s center_of_box = {0};

            for (u8 corner_idx = 0; corner_idx < 8; corner_idx++)
            {
                corner_wp[corner_idx] = glms_mat4_mulv(ndc2wp, ndc_corners[corner_idx]);
                corner_wp[corner_idx] = glms_vec4_scale(corner_wp[corner_idx], 1.f / corner_wp[corner_idx].w);

                center_of_box = glms_vec3_add(center_of_box, glms_vec3(corner_wp[corner_idx]));
            }
            center_of_box = glms_vec3_scale(center_of_box, 1.0f / 8.0f);

            f32 radius = 0.0f;
            for (u8 corner_idx = 0; corner_idx < 8; corner_idx++)
                radius = fmaxf(
                    glms_vec3_distance(
                        center_of_box, 
                        glms_vec3(corner_wp[corner_idx])
                    ),
                    radius
                );

            const f32 scale = 10.f;
            sphere_centers[sphere_idx] = glms_vec3_add(center_of_box, glms_vec3_scale(ctx.active_camera->direction.front, scale * sphere_idx));
            sphere_radiuss[sphere_idx] = radius;

            const f32 texel_size = (2.f * sphere_radiuss[sphere_idx]) / SHADOW_RESOLUTION;
            //sphere_centers[sphere_idx].x = floorf(sphere_centers[sphere_idx].x * texel_size) / texel_size;
            //sphere_centers[sphere_idx].y = floorf(sphere_centers[sphere_idx].y * texel_size) / texel_size;
        }

        for (u8 tex_idx = 0; tex_idx < DIRECTIONAL_SHADOW_MAP_COUNT; tex_idx++)
        {
            const f32 sphere_radius = sphere_radiuss[tex_idx];
            const mat4s ortho_projection = glms_ortho(-sphere_radius, sphere_radius, -sphere_radius, sphere_radius, -sphere_radius * 10.f, sphere_radius);

            GL_CHECK(glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, directional_light->internal.shadow_texid, 0, tex_idx));
            ASSERT(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
            GL_CHECK(glClear(GL_DEPTH_BUFFER_BIT));

            const vec3s light_position      = glms_vec3_add(sphere_centers[tex_idx], glms_vec3_negate(directional_light->direction));
            const mat4s lightview           = glms_look(light_position, directional_light->direction, AXIS.y); 
            const mat4s lightclipspace      = glms_mat4_mul(ortho_projection, lightview);

            directional_light->internal.shadowmap_matrix[tex_idx] = glms_mat4_mul(tranform_ndc2uv, lightclipspace);

            //TODO: use depth variants for each binded shader for the pass - bot recommended to use #define macros 
            //for different variants and inject the defines into string buffer 
            //example -
            //    #version 450 core
            //    layout(location = 0) in vec3 a_Position;
            //    #ifdef ALPHA_TEST
            //    layout(location = 1) in vec2 a_TexCoord;
            //    out vec2 v_TexCoord;
            //    #endif
            //    #ifdef USE_SKINNING
            //    layout(location = 2) in vec4 a_Weights;
            //    layout(location = 3) in uvec4 a_BoneIDs;
            //    layout(std140, binding = 1) uniform BoneBlock {
            //        mat4 u_BoneMatrices[128];
            //    };
            //    #endif

            renderqueue_dispatch_depthpass(
                ctx.renderqueue, 
                true, 
                (gluniforms_t) {
                    .count = 2,
                    .data = {
                        [0] = {
                            .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_CAMERA_PROJECTION],
                            .value.mat4 = ortho_projection
                        },
                        [1] = {
                            .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_CAMERA_VIEW],
                            .value.mat4 = lightview
                        },
                        //TODO: this shouldnt be here, having a depth varient for each shader would remove this
                        //from here
                    }
                }
            );
        }
    }

    GL_CHECK(glBindFramebuffer(GL_FRAMEBUFFER, 0));
    GL_CHECK(glViewport(0, 0, global_window->width, global_window->height));

    renderqueue_flush(ctx.renderqueue);
}

