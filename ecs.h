#pragma once
#include <poglib/basic.h>
#include "./ecs/entity.h"
#include "./ecs/component.h"
#include "poglib/application.h"
#include "poglib/basic/arena.h"
#include "poglib/basic/str.h"
#include "poglib/ecs/common.h"
#include "poglib/ecs/component/types.h"
#include "poglib/ecs/postprocess.h"
#include "poglib/ecs/serialization.h"
#include "poglib/ecs/systems/light.h"
#include "poglib/gfx/gl/framebuffer.h"
#include "poglib/gfx/gl/ubo.h"
#include "poglib/poggen.h"
#include "poglib/ecs/system.h"

//TODO: have single count entities to not have its own component pool like directional light since we wont be having 
//multiple instances of directional light running at a time. Similar can be said for cameras too. Have pools for things
//that will have multiple instances running at a given time and not for single instance active kinds.

ecs_t *         ecs_init(void);

u32                 ecs_entity_add(ecs_t * const self, const ecs_componentbundle_t component_config);

u32                 ecs_entity_add_at_index(ecs_t *const self, const u32 entity_id, const ecs_componentbundle_t component_config);

void                ecs_entity_deactivate(ecs_t *const self, const u32 entity_id);
u32                 ecs_entity_duplicate(ecs_t *const self, const u32 entity_id);
void                ecs_entity_remove(ecs_t * const self, const u32 entityId);

ecs_entity_query_t  ecs_entity_query_components(ecs_t *const self, const u32 entity_id, const u32 component_signature);

void                ecs_set_active_camera(ecs_t *const self, const u32 entity_id);
glcamera_t *        ecs_get_active_camera(ecs_t *const self);

void                ecs_patch_entity(ecs_t *const self, const u32 entity_id, const ecs_cmp_patch_payload_t request);

void                ecs_save_to_file(ecs_t *const self, const str_t filepath);
bool                ecs_load_savefile(ecs_t *const self, const str_t filepath);


ecs_componentbundle_t ecs_entity_get_componentbundle(ecs_t *const self, const u32 entity_id);

void            ecs_update(ecs_t *const self);
void            ecs_destroy(ecs_t *const self);


#ifndef IGNORE_ECS_IMPLEMENTATION

ecs_t * ecs_init(void)
{
    ASSERT(!global_ecs);

    arena_t *const arena    = arena_init(NULL);
    global_ecs              = arena_reserve(arena, sizeof(ecs_t));

    const u32 screen_width = global_window->width; 
    const u32 screen_height = global_window->height;

    *global_ecs = (ecs_t){
        .internal = {
            .entity_generator_counter = ECS_ENTITY_INVALID_ID,
            .active_camera  = NULL,
            .ubo            = glubo_init(sizeof(gllightbuffer_t), GL_UBO_BINDING_IDX_LIGHT),
            .fbo            = glframebuffer_depthonly_init(),
            .renderqueue    = renderqueue_init(),
        },
        .managers = {
            .entitymanager      = ecs_entitymanager(arena),
            .componentmanager   = ecs_componentmanager(arena),
            .systemmanager      = {0},
        },
        .postprocess_system = ecs_postprocess_systems_init(
            arena, 
            screen_width, 
            screen_height
        ),
        .arena = arena
    };

    ecs_add_all_core_systems(global_ecs);
    return global_ecs;
}


glcamera_t * ecs_get_active_camera(ecs_t *const self)
{
    ASSERT(self->internal.active_camera);
    return self->internal.active_camera;
}

void ecs_set_active_camera(ecs_t *const self, const u32 entity_id)
{
    const ecs_entity_query_t view           = ecs_entity_query_components(self, entity_id, ECS_CMP_CAMERA);
    ecs_component_camera_t *const camera    = view.entity_cmp_data[ECS_CMP_CAMERA_IDX];
    ASSERT(camera);

    self->internal.active_camera = &camera->camera;
}

void ecs_patch_entity(ecs_t *const self, const u32 entity_id, const ecs_cmp_patch_payload_t request)
{
    ecs_componentmanager_patch_entity_components(
        &self->managers.componentmanager, 
        entity_id,
        request
    );
}

u32 ecs_entity_add(ecs_t *const self, const ecs_componentbundle_t component_config)
{
    const ecs_componentbundle_t modified_config = component_config;

    const ecs_entity_t new_entity = {
        .id                     = ++self->internal.entity_generator_counter,
        .component_signature    = modified_config.signature,
    };

    ecs_entitymanager_add(
        &self->managers.entitymanager, 
        new_entity
    );

    ecs_componentmanager_add(
        &self->managers.componentmanager,
        new_entity.id,
        modified_config
    );
    return new_entity.id;
}

u32 ecs_entity_add_at_index(ecs_t *const self, const u32 entity_id, const ecs_componentbundle_t component_config)
{
    if (ecs_entitymanager_does_entity_exist(&self->managers.entitymanager, entity_id))
        eprint("entity id (%u) already exist", entity_id);

    const ecs_entity_t new_entity = {
        .id                     = entity_id,
        .component_signature    = component_config.signature,
    };

    ecs_entitymanager_add(
        &self->managers.entitymanager, 
        new_entity
    );

    ecs_componentmanager_add(
        &self->managers.componentmanager,
        new_entity.id,
        component_config
    );
    return new_entity.id;
}

u32 ecs_entity_duplicate(ecs_t *const self, const u32 entity_id)
{
    const u64 entity_idx = (u64)hashtable_get_value(
        &self->managers.entitymanager.entityid_to_entityidx_lookup, (hashtable_key_t) {
            .u32 = entity_id
        });

    const ecs_componentbundle_t component_config = ecs_componentmanager_get_componentbundle_from_existing_entity(
        &self->managers.componentmanager, 
        *(ecs_entity_t *)slot_get_value(&self->managers.entitymanager.entities, entity_idx)
    );

    return ecs_entity_add(self, component_config);
}


ecs_componentbundle_t ecs_entity_get_componentbundle(ecs_t *const self, const u32 entity_id)
{
    const ecs_entity_t entity = ecs_entitymanager_get_entity(&self->managers.entitymanager, entity_id);
    const ecs_entity_query_t query = ecs_entity_query_components(
        self, entity.id, entity.component_signature
    );

    const ecs_componentbundle_t bundle = {
        .signature = entity.component_signature,
        .component = {0}
    };

    for (u32 cmp_idx = 0; cmp_idx < ECS_CMP_COUNT; cmp_idx++)
    {
        const ecs_component_type cmp_type = 1 << cmp_idx;
        if ((entity.component_signature & cmp_type) == 0) continue;

        const void *const src   = query.entity_cmp_data[cmp_idx];
        void *const dest        = (void *)&bundle.component[cmp_idx];
        const u64 cmp_size      = ecs_component__internal_get_componenttype_size(cmp_type);
        memcpy(dest, src, cmp_size);
    }
    return bundle;
}

void ecs_entity_deactivate(ecs_t *const self, const u32 entity_id)
{
    const ecs_entity_t entity = ecs_entitymanager_get_entity(&self->managers.entitymanager, entity_id);

    ecs_patch_entity(self, entity_id, (ecs_cmp_patch_payload_t) {
        .patch_type = ECS_PATCH_CMP_ACTIVE_FIELD,
        .is_active = false,
        .signature = entity.component_signature
    });
}

void ecs_entity_remove(ecs_t *const self, const u32 entityId)
{
    ecs_entitymanager_remove(&self->managers.entitymanager, entityId);
    ecs_componentmanager_removeall(
        &self->managers.componentmanager,
        entityId
    );
}

void ecs_update(ecs_t *const self)
{
    ASSERT(self);

    ecs_componentmanager_update(&self->managers.componentmanager);

    const ecs_systemmanager_t *const manager = &self->managers.systemmanager;
    if (!manager->count) return;

    for (u8 idx = 0; idx < ECS_SYSTEM_MAX_COUNT; idx++)
    {
        if (!manager->systems[idx].callback) continue;

        manager->systems[idx].callback(
            &self->managers.componentmanager,
            (ecs_system_ctx_t) {
                .active_camera = self->internal.active_camera,
                .renderqueue = &self->internal.renderqueue,
                .dt = APPLICATION_UPDATE_FIXED_TIME_STEP,
                .ubo = &self->internal.ubo,
                .fbo = self->internal.fbo,
            }
        );
    }
}

ecs_entity_query_t ecs_entity_query_components(ecs_t *const self, const u32 entity_id, const u32 component_signature)
{
    return ecs_componentmanager__internal__query_components(&self->managers.componentmanager, entity_id, component_signature);
}

void ecs_destroy(ecs_t *const self)
{
    ecs_postprocess_sytems_destroy(&self->postprocess_system);
    glubo_destroy(&self->internal.ubo);
    renderqueue_destroy(&self->internal.renderqueue);
    arena_destroy(self->arena);
}


bool ecs_load_savefile(ecs_t *const self, const str_t filepath)
{
    ASSERT(self);
    if (self->internal.entity_generator_counter >= WORKBENCH_RESERVED_ENTITY_ID_COUNT) 
        eprint("Clear scene's ecs before loading a save file");

    ASSERT(filepath.data);
    ASSERT(filepath.len > 0);
    if (!file_check_exist(filepath.data))
        return false;

    ASSERT(arena_is_init(self->arena));
    ASSERT(global_engine);
    logging("ECS save file `"STR_FMT"` exist, loading it.", STR_ARG(filepath));

    arena_t *const scratch = arena_init(NULL);
    str_t buffer = str_read_file_to_str(scratch, filepath);
    {
        const str_views_t lines     = str_split(buffer, '\n', scratch);
        u64 line_cursor             = ecs_serializer_validate_header(lines);
        const hashtable_t assetid_remaps = ecs_serializer_load_all_assets(global_ecs, scratch, global_runtimectx->stringpool, lines, &line_cursor);

        if (!str_cmp(lines.views[line_cursor], ECS_SERIALIZER_SECTIONS[ECS_SERIALIZER_SECTION_ENTITIES].begin))
            eprint(STR_FMT" missing", STR_ARG(ECS_SERIALIZER_SECTIONS[ECS_SERIALIZER_SECTION_ENTITIES].begin));

        u32 max_entity_id = 0;
        line_cursor++;
        while(true)
        {
            if (str_cmp(lines.views[line_cursor], ECS_SERIALIZER_SECTIONS[ECS_SERIALIZER_SECTION_ENTITIES].end)) {
                break;
            }

            u64 entity_id = 0, entity_signature = 0;
            sscanf(str_lstrip(lines.views[line_cursor++], '\t').data, "entity ""%"SCNu64" ""%"SCNu64, &entity_id, &entity_signature);

            ecs_componentbundle_t bundle = {
                .signature = entity_signature,
                .component = {0}
            };

            ASSERT(entity_id != ECS_ENTITY_INVALID_ID);

            for (u32 cmp_idx = 0; cmp_idx < ECS_CMP_COUNT; cmp_idx++)
            {
                if ((entity_signature & (1 << cmp_idx)) == 0)
                    continue;

                line_cursor += ECS_COMPONENT_SERIALIZER_LOOKUP[cmp_idx].deserializer(
                        lines, 
                        line_cursor,
                        &bundle.component[cmp_idx],
                        self->arena,
                        &assetid_remaps
                        );
                line_cursor += 1;
            }
            ecs_entity_add_at_index(self, entity_id, bundle);
            max_entity_id = MAX(max_entity_id, entity_id);
        }

        logging("ECS save file loaded successfully, %u entities restored", self->managers.entitymanager.entities.len);
        self->internal.entity_generator_counter = max_entity_id;
    } 
    arena_destroy(scratch);

    return true;
}

void ecs_save_to_file(ecs_t *const self, const str_t filepath)
{
    ASSERT(self);
    ASSERT(global_engine);

    file_t f = file_init(filepath.data, "w");

    //NOTE: writes the save file header
    {
        file_writeline(&f, ECS_SERIALIZER_SECTIONS[ECS_SERIALIZER_SECTION_HEADER].begin.data);
            file_writeline(&f, "\n");
            file_writeline(&f, "\tsystem:ecs\n");
            file_writeline(&f, "\tversion:"ECS_VERSION"\n");
        file_writeline(&f, ECS_SERIALIZER_SECTIONS[ECS_SERIALIZER_SECTION_HEADER].end.data);
        file_writeline(&f, "\n");
    }

    //NOTE: writes the assest to file
    {
        file_writeline(&f, ECS_SERIALIZER_SECTIONS[ECS_SERIALIZER_SECTION_ASSETS].begin.data);
        file_writeline(&f, "\n");
            assetmanager_write_assetmeta_data_to_file(&global_engine->systems.assets, &f);
        file_writeline(&f, ECS_SERIALIZER_SECTIONS[ECS_SERIALIZER_SECTION_ASSETS].end.data);
        file_writeline(&f, "\n");
    }

    //NOTE: writes the entities to file
    file_writeline(&f, ECS_SERIALIZER_SECTIONS[ECS_SERIALIZER_SECTION_ENTITIES].begin.data);
    file_writeline(&f, "\n");
    {
        slot_iterator(&self->managers.entitymanager.entities, iter)
        {
            const ecs_entity_t *const entity = (ecs_entity_t *)iter;

            if (entity->id < WORKBENCH_RESERVED_ENTITY_ID_COUNT) continue;
            if (!entity->component_signature) continue;

            const ecs_entity_query_t query = ecs_entity_query_components(
                self, entity->id, entity->component_signature
            );

            //NOTE: i thinks its better to have the scene (which is loaded from a glb file) to remain out
            //of the save file. Since currently i dont see any need to collide the two - i guess later 
            //when the editor is expanded on, further modification can be made on meshes in the scene - we 
            //could follow how we did for existing assets and updte the asset id for the scene loaded meshes 
            //remapped to new loaded asset id internally
            const ecs_component_mesh_t *const mesh_cmp = query.entity_cmp_data[ECS_CMP_MESH_IDX];
            if (mesh_cmp && mesh_cmp->is_scene_instanced) 
                continue;

            buffer(512) buf = {0};
            snprintf((char *)buf.raw_data, sizeof(buf.raw_data),
                "\tentity %u %u\n", entity->id, entity->component_signature);
            file_writeline(&f, (char *)buf.raw_data);

            for (u8 cmp_idx = 0; cmp_idx < ECS_CMP_COUNT; cmp_idx++)
            {
                const ecs_component_type cmp_type = 1 << cmp_idx;
                if ((entity->component_signature & cmp_type) == 0) continue;

                ASSERT(ECS_COMPONENT_SERIALIZER_LOOKUP[cmp_idx].serializer);

                ECS_COMPONENT_SERIALIZER_LOOKUP[cmp_idx].serializer(
                    &f, query.entity_cmp_data[cmp_idx]
                );
            }
        }
    }
    file_writeline(&f, ECS_SERIALIZER_SECTIONS[ECS_SERIALIZER_SECTION_ENTITIES].end.data);
    file_writeline(&f, "\n");
    file_destroy(&f);
    logging("ECS state saved to file `%.*s`", filepath.len, filepath.data);
}


void ecs_render(ecs_t *const self) 
{
    renderqueue_dispatch(&self->internal.renderqueue);
}

void ecs_render_postprocess(ecs_t *const self, const glframebuffer_t hdr)
{
#if 0
    const u32 screen_width; 
    const u32 screen_height;

    ecs_postprocess_systems_on_screen_dimension_change(
        &self->postprocess_system, 
        screen_width, 
        screen_height
    );
#endif

    ecs_postprocess_sytems_update(
        &self->postprocess_system, 
        &(ecs_render_resouce_t) {
            .hdr_fbo = hdr,
        }
    );
}


#endif

