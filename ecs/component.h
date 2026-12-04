#pragma once
#include <poglib/basic.h>
#include <poglib/math.h>

#include "./common.h"
#include "./component/types.h"
#include "poglib/basic/common.h"
#include "poglib/basic/ds/hashtable.h"
#include "poglib/basic/ds/slot.h"
#include "poglib/basic/util.h"
#include "poglib/ecs/component/colliderbatchqueue.h"
#include "poglib/ecs/component/init.h"


ecs_componentmanager_t          ecs_componentmanager(arena_t *const arena);
void                            ecs_componentmanager_update(ecs_componentmanager_t *const self);
void                            ecs_componentmanager_add(ecs_componentmanager_t *const self, const u32 entityId, const ecs_componentbundle_t component_config);
void                            ecs_componentmanager_remove(ecs_componentmanager_t *const self, const u32 entity_id, const ecs_component_type type);
void                            ecs_componentmanager_removeall(ecs_componentmanager_t *const self, const u32 entity_id);
ecs_component_entry_t           ecs_componentmanager_get_component(const ecs_componentmanager_t * const self, const u32 entity_id, const ecs_component_type cmp_type);
void                            ecs_componentmanager_patch_entity_components(ecs_componentmanager_t *const self, const u32 entity_id, const ecs_cmp_patch_payload_t request);
ecs_componentbundle_t           ecs_componentmanager_get_componentbundle_from_existing_entity(ecs_componentmanager_t *const self, const ecs_entity_t entity);


#ifndef IGNORE_ECS_COMPONENT_IMPLEMENTATION

void ecs_componentmanager__internal__cmp_cleanup(const ecs_component_type type, const ecs_component_poolentry_t *poolentry);

u16 ecs_component__internal_get_componenttype_size(const ecs_component_type type)
{
    switch(type)
    {
        case ECS_CMP_TRANSFORM:         return sizeof(ecs_component_transform_t);
        case ECS_CMP_MODEL:             return sizeof(ecs_component_model_t);
        case ECS_CMP_MESH:              return sizeof(ecs_component_mesh_t);
        case ECS_CMP_INPUT:             return sizeof(ecs_component_input_t);
        case ECS_CMP_MATERIAL:          return sizeof(ecs_component_material_t);
        case ECS_CMP_CAMERA:            return sizeof(ecs_component_camera_t);
        case ECS_CMP_COLLIDER:          return sizeof(ecs_component_collider_t);
        case ECS_CMP_SPRITE:            return sizeof(ecs_component_sprite_t);
        case ECS_CMP_POINT_LIGHT:       return sizeof(ecs_component_light_t);
        case ECS_CMP_ANIMATION:         return sizeof(ecs_component_animation_t);
        case ECS_CMP_DIRECTIONAL_LIGHT: return sizeof(ecs_component_directional_light_t);
        case ECS_CMP_CUSTOM_TAGS:       return sizeof(ecs_component_customtags_t);
        case ECS_CMP_SIBLINGS:          return sizeof(ecs_component_siblings_t);
        default: eprint("missing component type - not implemented");
    }
}

u32 ecs_componentmanager__internal_get_pool_capacity(const ecs_component_type type)
{
    switch(type)
    {
        case ECS_CMP_CAMERA:            return 10;
        case ECS_CMP_POINT_LIGHT:       return ECS_LIGHT_MAX;
        case ECS_CMP_DIRECTIONAL_LIGHT: return 1;
        default:                        return ECS_ENTITY_MAX_COUNT;
    }
}

ecs_componentmanager_t ecs_componentmanager(arena_t *arena)
{
    ecs_componentmanager_t o = {
        .componentpool_slots = slot_init(ECS_CMP_COUNT, sizeof(slot_t), arena),
        .entity2components_lookup = hashtable_init(
            ECS_ENTITY_MAX_COUNT,
            HT_KEY_TYPE_U32,
            (ht_value_type) {
                .type = HT_STORAGE_BY_VALUE,
                .size = sizeof(i16[ECS_CMP_COUNT])
            },
            arena
        ),
        .internal = {
            .colliderbatch  = colliderbatchqueue(arena),
        }
    };

    slot_fill_empty(&o.componentpool_slots);

    for (u16 comp_idx = 0; comp_idx < ECS_CMP_COUNT; comp_idx++)
    {
        const ecs_component_type componenttype = 1 << comp_idx;
        slot_t * const packedcmp_slot          = slot_get_value(&o.componentpool_slots, comp_idx);

        //NOTE: pool data - since cmp_size is dynamic, we cant have struct to encapulate this easily
        // u32          / bool      / <cmp_size>
        // [ entity_id ][is_active][ component data ]
        *packedcmp_slot = slot_init(
            ecs_componentmanager__internal_get_pool_capacity(componenttype),
            ECS_CMP_POOL_HEADER_SIZE + ecs_component__internal_get_componenttype_size(componenttype), 
            arena
        );
    }
    return o;
}

//Brian Kernighan’s Algorithm.
u32 ecs_componentmanager__internal_get_component_count(u32 signature) {
    u32 count = 0;
    while (signature > 0) {
        signature &= (signature - 1);
        count++;
    }
    return count;
}


void ecs_component__internal_bundle_validate_and_initalize_internals(ecs_componentbundle_t *const config)
{
    i32 idx = ECS_CMP_INVALID_IDX;
    while(true)
    {
        if (++idx == ECS_CMP_COUNT)
            break;

        const ecs_component_type cmp_type = (ecs_component_type)(1 << idx);
        if (!(config->signature & (u32)cmp_type))
            continue;

        switch(cmp_type)
        {
            case ECS_CMP_TRANSFORM: {
                if (config->component[ECS_CMP_TRANSFORM_IDX].transform.orientation.w == 0.00f) {
                    config->component[ECS_CMP_TRANSFORM_IDX].transform.orientation = GLM_QUAT_IDENTITY;
                } else {
                    config->component[ECS_CMP_TRANSFORM_IDX].transform.orientation = glms_quat_normalize(config->component[ECS_CMP_TRANSFORM_IDX].transform.orientation);
                }

                if (config->component[ECS_CMP_TRANSFORM_IDX].transform.scale.x == 0.00f 
                        && config->component[ECS_CMP_TRANSFORM_IDX].transform.scale.y == 0.00f 
                        && config->component[ECS_CMP_TRANSFORM_IDX].transform.scale.z == 0.00f) {
                    config->component[ECS_CMP_TRANSFORM_IDX].transform.scale = vec3f(1.0f);
                }

            } break;
            case ECS_CMP_COLLIDER: {
                ASSERT(config->signature & (ECS_CMP_TRANSFORM));

                const ecs_component_transform_t t = config->component[ECS_CMP_TRANSFORM_IDX].transform;
                config->component[ECS_CMP_COLLIDER_IDX].collider.internal.orientation   = t.orientation;
                config->component[ECS_CMP_COLLIDER_IDX].collider.internal.position      = t.position;
                config->component[ECS_CMP_COLLIDER_IDX].collider.internal.scale         = t.scale;

            } break;

            case ECS_CMP_MESH: 
                ASSERT(config->signature & (ECS_CMP_TRANSFORM));
                if (!config->component[ECS_CMP_MESH_IDX].mesh.for_editor_only)
                    ASSERT(config->signature & (ECS_CMP_MATERIAL));
            break;

            case ECS_CMP_MODEL: 
                ASSERT(config->signature & (ECS_CMP_TRANSFORM));
                ASSERT(config->signature & (ECS_CMP_MATERIAL));
                memset(&config->component[ECS_CMP_MODEL_IDX].model.internal, 0, sizeof(config->component[ECS_CMP_MODEL_IDX].model.internal));
            break;
            case ECS_CMP_INPUT:
                ASSERT(config->signature & (ECS_CMP_TRANSFORM));
                if (config->component[ECS_CMP_CAMERA_IDX].camera.mode == ECS_CMP_CAMERA_MODE_ORBIT_FOLLOW) {
                    ASSERT(config->signature & (ECS_CMP_CAMERA));
                }
            break;
            case ECS_CMP_MATERIAL:
                ASSERT(config->signature & (ECS_CMP_TRANSFORM));
            break;
            case ECS_CMP_CAMERA :
                ASSERT(config->signature & (ECS_CMP_TRANSFORM));
            break;

            case ECS_CMP_DIRECTIONAL_LIGHT:
                ASSERT(!(config->signature & ECS_CMP_POINT_LIGHT));
                 gl_directional_light_shadow_texture_init(&config->component[ECS_CMP_DIRECTIONAL_LIGHT_IDX].directional_light);
            break;
        }
    }
}

ecs_componentbundle_t ecs_componentmanager__internal__add_box_collider_for_editor_only(ecs_componentbundle_t config)
{
#ifdef DEBUG
    if ((config.signature & (ECS_CMP_COLLIDER))) return config;

    const vec3s position    = config.component[ECS_CMP_TRANSFORM_IDX].transform.position;
    const vec3s scale       = config.component[ECS_CMP_TRANSFORM_IDX].transform.scale;

    config.signature |= ECS_CMP_COLLIDER;
    config.component[ECS_CMP_COLLIDER_IDX].collider = (ecs_component_collider_t) {
        .type = ECS_COLLIDER_RIGIDBODY,
        .shape_type = COLLIDER_SHAPE_TYPE_SCALABLE_CUBE,
        .motion_type = JPH_MotionType_Static,
        .object_layer_type = 0,
        .dim.cube = {
            .half_depth = scale.z,
            .half_width = scale.x,
            .half_height = scale.y,
        },
        .internal = {
            .position = position,
            .orientation = GLM_QUAT_IDENTITY,
            .scale = scale
        }
    };
    return config;
#else
    return config;
#endif
}

void ecs_componentmanager_add(ecs_componentmanager_t *const self, const u32 entity_id, ecs_componentbundle_t config)
{
    const u32 cmp_count = ecs_componentmanager__internal_get_component_count(config.signature);
    ASSERT(cmp_count > 0);

    ecs_component__internal_bundle_validate_and_initalize_internals(&config);

    config = ecs_componentmanager__internal__add_box_collider_for_editor_only(config);

    i16 *cmp_indexes = hashtable_has_key(&self->entity2components_lookup, (hashtable_key_t){ .u32 = entity_id }) 
        ? (i16 *)hashtable_get_value(&self->entity2components_lookup, (hashtable_key_t){ .u32 = entity_id })
        : NULL;

    i16 cmp_idx_buffer[ECS_CMP_COUNT];
    if (cmp_indexes)    memcpy(cmp_idx_buffer, cmp_indexes, sizeof(cmp_idx_buffer));
    else                ARRAY_FILL(cmp_idx_buffer, ECS_CMP_INVALID_IDX);

    i16 cmp_idx_count = ECS_CMP_INVALID_IDX;

    while(true)
    {
        if (++cmp_idx_count == ECS_CMP_COUNT)
            break;

        const ecs_component_type cmp_type               = 1 << cmp_idx_count;
        const bool component_type_exist_in_signature    = (config.signature & cmp_type);
        if (!component_type_exist_in_signature)
            continue;

        slot_t *const pool                  = slot_get_value(&self->componentpool_slots, cmp_idx_count);
        cmp_idx_buffer[cmp_idx_count]       = pool->len;
        const u16 cmp_size                  = ecs_component__internal_get_componenttype_size(cmp_type);

        //NOTE: buffer sized for largest component (ecs_component_material_t ~2.3KB + header)
        buffer(KB * 3) buf = {0};

        //NOTE: sets the entity id
        memcpy(buf.raw_data, &entity_id, sizeof(entity_id));
        //NOTE: sets active flag
        *(buf.raw_data + sizeof(u32)) = true;
        //NOTE: sets compnent data
        memcpy(buf.raw_data + ECS_CMP_POOL_HEADER_SIZE , &config.component[cmp_idx_count], cmp_size);

        ecs_component_poolentry_t *const entry = slot_insert(pool, pool->len, buf.raw_data, ECS_CMP_POOL_HEADER_SIZE + cmp_size);

        if (cmp_type == ECS_CMP_COLLIDER) {
            ecs_component_collider_t *const collider = (ecs_component_collider_t *)entry->entity_cmpdata;
            collider->internal.entity_id = entity_id;
            colliderbatchqueue_add(&self->internal.colliderbatch, collider);
        }
    }

    hashtable_insert(
        &self->entity2components_lookup, 
        (hashtable_key_t){ .u32 = entity_id }, 
        cmp_idx_buffer
    );
}

u32 ecs_componentmanager__internal_get_entity_id_from_pooldata(const void * const data)
{
    return *((u32 *)data);
}

void * ecs_componentmanager__internal_get_cmpdata_from_pooldata(const void * const data)
{
    void * const pooldata = (u8 *)data + ECS_CMP_POOL_HEADER_SIZE;
    return pooldata;
}

void ecs_componentmanager_remove(ecs_componentmanager_t *const self, const u32 entity_id, const ecs_component_type type)
{
    const u32 cmp_idx           = get_index_from_bitflag(type);
    slot_t *const componentpool = slot_get_value(&self->componentpool_slots, cmp_idx);

    if (!hashtable_has_key(&self->entity2components_lookup, (hashtable_key_t){ .u32 = entity_id })) return;

    i16 *cmp_idx_buffer = (i16 *)hashtable_get_value(
        &self->entity2components_lookup, 
        (hashtable_key_t){ .u32 = entity_id }
    );

    if (cmp_idx_buffer[cmp_idx] == ECS_CMP_INVALID_IDX) 
        return;

    const u16 index_of_cmp_to_remove                = cmp_idx_buffer[cmp_idx];
    const bool is_last_element                      = index_of_cmp_to_remove == (componentpool->len - 1);
    cmp_idx_buffer[cmp_idx]                         = ECS_CMP_INVALID_IDX;
    ecs_component_poolentry_t *entry                = slot_get_value(componentpool, index_of_cmp_to_remove);

    ecs_componentmanager__internal__cmp_cleanup(type, entry);

    if (is_last_element) {
        slot_delete(componentpool, index_of_cmp_to_remove);
        return;
    }

    //NOTE: swaps last item to deleted item's index

    const u32 last_element_data_idx                 = componentpool->len - 1;
    ecs_component_poolentry_t *last_poolentry       = slot_get_value(componentpool, last_element_data_idx);
    i16 *const cmp_buf                              = hashtable_get_value(&self->entity2components_lookup, (hashtable_key_t){ .u32 = last_poolentry->entity_id });
    cmp_buf[get_index_from_bitflag(type)]           = index_of_cmp_to_remove;
    hashtable_insert(&self->entity2components_lookup, (hashtable_key_t){ .u32 = last_poolentry->entity_id }, cmp_buf);

    const u32 full_allocation_size = ECS_CMP_POOL_HEADER_SIZE + ecs_component__internal_get_componenttype_size(type);
    slot_delete(componentpool, index_of_cmp_to_remove);
    slot_insert(componentpool, index_of_cmp_to_remove, last_poolentry, full_allocation_size);
    slot_delete(componentpool, last_element_data_idx);
}


void ecs_componentmanager_removeall(ecs_componentmanager_t * const self, const u32 entity_id)
{
    for (u16 cmp_idx = 0; cmp_idx < ECS_CMP_COUNT; cmp_idx++)
    {
        const ecs_component_type type = 1 << cmp_idx;
        ecs_componentmanager_remove(
            self, 
            entity_id, 
            type
        );
    }
}

ecs_component_entry_t ecs_componentmanager_get_component_from_pool(const slot_t *pool, const ecs_component_type pool_type, const u32 entity_id, const hashtable_t * const entity2components_lookup)
{
    const i16 *cmp_index_buffer = hashtable_get_value(entity2components_lookup, (hashtable_key_t){ .u32 = entity_id });
    const i16 cmp_index = cmp_index_buffer[get_index_from_bitflag(pool_type)];
    ASSERT(cmp_index >= 0);

    return (ecs_component_entry_t) {
        .type = pool_type,
        .entity_id = ecs_componentmanager__internal_get_entity_id_from_pooldata(slot_get_value(pool, cmp_index)),
        .data = ecs_componentmanager__internal_get_cmpdata_from_pooldata(slot_get_value(pool, cmp_index))
    };
}

ecs_component_entry_t ecs_componentmanager_get_component(const ecs_componentmanager_t * const self, const u32 entity_id, const ecs_component_type cmp_type)
{
    ASSERT(self);
    const u32 cmptype_index = get_index_from_bitflag(cmp_type);

    const slot_t *cmp_pool = slot_get_value(&self->componentpool_slots, cmptype_index);
    ASSERT(cmp_pool);

    return ecs_componentmanager_get_component_from_pool(cmp_pool, cmp_type, entity_id, &self->entity2components_lookup);

}

ecs_entity_query_t ecs_componentmanager__internal__query_components(const ecs_componentmanager_t * const self, const u32 entity_id, const u32 component_signature)
{
    ASSERT(self);
    ASSERT(entity_id > 0);
    ASSERT(component_signature > 0);

    ecs_entity_query_t result = {0};

    const i16 *const cmp_idx_buffer = hashtable_get_value(&self->entity2components_lookup, (hashtable_key_t){ .u32 = entity_id });

    for (u16 cmp_idx = 0; cmp_idx < ECS_CMP_COUNT; cmp_idx++)
    {
        if (!(component_signature & (1 << cmp_idx)))
            continue;

        if (cmp_idx_buffer[cmp_idx] == ECS_CMP_INVALID_IDX) {
            result.entity_cmp_data[cmp_idx] = NULL;
            continue;
        }

        const slot_t *const pool = slot_get_value(&self->componentpool_slots, cmp_idx);
        result.entity_cmp_data[cmp_idx] = ecs_componentmanager__internal_get_cmpdata_from_pooldata(
            slot_get_value(pool, cmp_idx_buffer[cmp_idx])
        );
    }

    return result;
}

void ecs_componentmanager__internal_update_cmpdata(const ecs_cmp_patch_payload_t request, const ecs_component_type cmp_type, const ecs_component_poolentry_t *entry)
{
#if 0
    switch(cmp_type)
    {
        case ECS_CMP_COLLIDER: {
            const ecs_component_collider_t *const collider = (ecs_component_collider_t *)entry->entity_cmpdata;
            if (!request.is_active) {
                JPH_BodyInterface_RemoveBody(
                    global_joltphysics_instance->bodyinterface, 
                    collider->type == ECS_COLLIDER_RIGIDBODY ? collider->body.rigid.body_ids[0] : collider->body.soft.bodyid
                );
            } else {
                JPH_BodyInterface_AddBody(
                    global_joltphysics_instance->bodyinterface, 
                    collider->type == ECS_COLLIDER_RIGIDBODY ? collider->body.rigid.body_ids[0] : collider->body.soft.bodyid,
                    JPH_Activation_Activate
                );
            }
        } break;

        default: return;
    }
#endif
}

void ecs_componentmanager_patch_entity_components(ecs_componentmanager_t *const self, const u32 entity_id, const ecs_cmp_patch_payload_t request)
{
    ASSERT(self);
    ASSERT(entity_id >= 0);
    ASSERT(request.signature >= 0);

    const i16 *const cmp_idx_buffer = hashtable_get_value(&self->entity2components_lookup, (hashtable_key_t){ .u32 = entity_id });

    for (u16 cmp_idx = 0; cmp_idx < ECS_CMP_COUNT; cmp_idx++)
    {
        if (!(request.signature & (1 << cmp_idx)))
            continue;

        if (cmp_idx_buffer[cmp_idx] == ECS_CMP_INVALID_IDX) 
            eprint("Trying to query unavailble component type idx `%i` from entity id `%i`", cmp_idx, entity_id);


        const slot_t *const pool = slot_get_value(&self->componentpool_slots, cmp_idx);

        ecs_component_poolentry_t *const entry = slot_get_value(pool, cmp_idx_buffer[cmp_idx]);
        ASSERT(entry);

        switch(request.patch_type)
        {
            case ECS_PATCH_CMP_ACTIVE_FIELD:
                entry->is_active = request.is_active;
            break;
            default: eprint("invalid patch request type");
        }

        ecs_componentmanager__internal_update_cmpdata(request, 1 << cmp_idx, entry);
    }
}

void ecs_componentmanager_update(ecs_componentmanager_t *const self)
{
    colliderbatchqueue_upload_to_jolt(&self->internal.colliderbatch);
}

INTERNAL void ecs_componentmanager__internal__cmp_cleanup(const ecs_component_type type, const ecs_component_poolentry_t *const poolentry)
{
    switch(type)
    {
        case ECS_CMP_COLLIDER: {
            const ecs_component_collider_t *collider = (ecs_component_collider_t *)poolentry->entity_cmpdata;
            const u32 body_id = collider->type == ECS_COLLIDER_RIGIDBODY ? collider->body.rigid.body_ids[0] : collider->body.soft.bodyid;

            if (collider->type == ECS_COLLIDER_RIGIDBODY) {
                if (body_id) {
                    JPH_BodyInterface_RemoveAndDestroyBody(
                        global_joltphysics_instance->bodyinterface, 
                        body_id
                    );
                } else if (collider->body.rigid.kinematicbody) {
                    JPH_CharacterBase_Destroy((JPH_CharacterBase *)collider->body.rigid.kinematicbody);
                }
            } else if (collider->type == ECS_COLLIDER_SOFTBODY) {
                if (body_id) {
                    JPH_BodyInterface_RemoveAndDestroyBody(
                        global_joltphysics_instance->bodyinterface, 
                        body_id
                    );
                }
            }
        } break;

        default: return;
    }
}


ecs_componentbundle_t ecs_componentmanager_get_componentbundle_from_existing_entity(ecs_componentmanager_t *const self, const ecs_entity_t entity)
{
    const ecs_entity_query_t query = ecs_componentmanager__internal__query_components(
        self, entity.id, entity.component_signature
    );

    ecs_componentbundle_t dest = { 
        .signature = entity.component_signature,
        .component = {0}
    };

    for (u8 cmp_idx = 0; cmp_idx < ECS_CMP_COUNT; cmp_idx++)
    {
        const ecs_component_type cmp_type = 1 << cmp_idx;
        if ((entity.component_signature & cmp_type) == 0) continue;

        ASSERT(query.entity_cmp_data[cmp_idx]);

        const u16 cmp_size = ecs_component__internal_get_componenttype_size(cmp_type);
        memcpy(&dest.component[cmp_idx], query.entity_cmp_data[cmp_idx], cmp_size);
    }

    return dest;
}

#endif

