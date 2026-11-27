#pragma once
#include <poglib/poggen.h>
#include "poglib/ecs/common.h"
#include "poglib/ecs/component.h"
#include "poglib/ecs/component/material_texture_resolver.h"
#include "poglib/ecs/component/material_uniform_resolver.h"
#include "poglib/ecs/component/types.h"
#include "poglib/math/la.h"
#include "poglib/pipeline/render/render_queue.h"
#include "poglib/poggen.h"
#include "poglib/util/asset.h"
#include "poglib/util/assetmanager.h"
#include "poglib/util/workbench/common.h"

void ecs_system_render_mesh(ecs_componentmanager_t *const cmp_manager, const ecs_system_ctx_t ctx)
{
    ASSERT(global_engine);
    ASSERT(ctx.active_camera);

    slot_t *primary_pool = slot_get_value(&cmp_manager->componentpool_slots, ECS_CMP_MESH_IDX);

    slot_iterator(primary_pool, ITER)
    {
        const ecs_component_poolentry_t * const entry = (ecs_component_poolentry_t *)ITER;
        if (!entry->is_active) continue;

        const ecs_component_mesh_t *const mesh = (ecs_component_mesh_t *)entry->entity_cmpdata;

        if (mesh->for_editor_only && !global_workbench->is_active) continue;

        const u32 asset_id = mesh->asset_id;

        const gpu_asset_t *gpu_loaded_asset = (gpu_asset_t *)assetmanager_get_gpu_loaded_asset_async(
            &global_engine->systems.assets, 
            asset_id
        );
        if (!gpu_loaded_asset)
            continue;

        gpu_mesh_primitive_t *mesh_primtive = gpu_loaded_asset->meshes.data[mesh->mesh_idx]->primitives[mesh->primitive_idx];
        ASSERT(mesh_primtive);

        const bool is_editor_selected = global_workbench->editor.current_selected_entity_id == entry->entity_id
            || global_workbench->editor.mouse_closest_to_entity_id == entry->entity_id;

        const ecs_entity_query_t view = ecs_componentmanager__internal__query_components(
            cmp_manager, 
            entry->entity_id, 
            ECS_CMP_MATERIAL | ECS_CMP_TRANSFORM | ECS_CMP_SPRITE);

        ecs_component_material_t *material = view.entity_cmp_data[ECS_CMP_MATERIAL_IDX];
        ASSERT(material);

        const ecs_component_transform_t *transform = view.entity_cmp_data[ECS_CMP_TRANSFORM_IDX];
        ASSERT(transform);

        const u32 shader_asset_id = mesh->for_editor_only ? global_workbench->primitives.mesh_shader_id : material->shader_asset_id;
        const glshader_t *shader = assetmanager_get_assetresource(&global_engine->systems.assets, ASSET_TYPE_GLSL_SHADER, shader_asset_id);
        ASSERT(shader);

        gltexturelist_t texturelist = ecs_material_get_texturelist_for_mesh(material, mesh->primitive_idx);
        gluniforms_t uniforms = material->internal.uniform_values;

        //NOTE: resolve texture & uv
        const ecs_component_sprite_t *sprite_cmp = view.entity_cmp_data[ECS_CMP_SPRITE_IDX];
        box_t uv = {0};
        if (sprite_cmp)
        {
            spriteatlas_t *const atlas = (spriteatlas_t *)assetmanager_get_assetresource(
                &global_engine->systems.assets, 
                ASSET_TYPE_TEXTURE_SPRITE_ATLAS, 
                sprite_cmp->spritesheet_asset_id
            );
            uv = spriteatlas_get_sprite(atlas, sprite_cmp->sprite_idx);
            eprint("TODO: sprite doesnt have binding id configured");
            texturelist.items[texturelist.count++] = (gltextureitem_t){
                .type = GL_TEXTURE_TYPE_DEFAULT,
                .tex_id = atlas->texture.id,
                .is_srgb = atlas->texture.is_srgb,
            };
        }


        //NOTE: resolve all lighting related textures and uniforms bindings
        if (material->internal.lighting.count) 
        {
            uniforms.data[uniforms.count++] = (gluniform_t) {
                .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_SHADOWMAP_MATRIX],
                .value.mat4s = {
                    .count = material->internal.lighting.count,
                    .data = material->internal.lighting.lightview_matrices,
                }
            };

            for(u8 tex_idx = 0; tex_idx < material->internal.lighting.count; tex_idx++) 
            {
                texturelist.items[texturelist.count++] = (gltextureitem_t){
                    .tex_id = material->internal.lighting.shadowmap_tex_ids[tex_idx],
                    .is_srgb = false,
                    .binding_id = ECS_RESERVED_TEXTURE_SLOT_SHADOWMAP_IDX,
                    .type = GL_TEXTURE_TYPE_ARRAY
                };
            }
        }

        const rendercommand_t command = {
            .disable_backface_culling = mesh->disable_backface_culling,
            .include_in_depth_pass = material->cast_shadow,
            .vtx = {
                .data.primitive = mesh_primtive,
            },
            .enable_wireframe = false,
            .instance = {
                .raw_data = &(rendercommand_instance_primitive_mesh_t) {
                    .translation = (vec4f_t) { transform->position.x, transform->position.y, transform->position.z, 0.f },
                    .scale = (vec4f_t) { transform->scale.x, transform->scale.y,  transform->scale.z,  0.f },
                    .orientation = *(vec4f_t *)&transform->orientation,
                    .color = is_editor_selected ? COLOR_RED : ecs_material_get_basecolor_for_mesh(material, mesh->primitive_idx),
                    .uv = uv,
                },
                .size = sizeof(rendercommand_instance_primitive_mesh_t)
            },
            .material = {
                .texture = texturelist,
                .shader = {
                    .data = (glshader_t *)shader,
                    .uniforms = uniforms,
                }
            }
        };

        renderqueue_pass_command(
            mesh->for_editor_only ? &global_workbench->renderqueue : ctx.renderqueue, 
            command
        );
    }
}
