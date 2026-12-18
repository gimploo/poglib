#pragma once
#include <poglib/basic.h>
#include <poglib/math.h>
#include "joltc.h"
#include "poglib/math/la.h"
#include "poglib/util/workbench/common.h"

#define POGGEN_RESERVED_OBJECT_LAYER_TYPE    0                   //NOTE: used primarily in the workbench for selecting entities

typedef struct {

    bool                is_hit;
    JPH_RayCastResult   result;
    vec3s               hitposition;

} joltraycast_result_t;

typedef struct {

    u32 count;
    JPH_RayCastResult results[32];

} joltraycast_results_t;

typedef struct {

    bool                is_hit;
    JPH_ShapeCastResult result;
    vec3s               hitposition;
    vec3s               hitnormal;

} joltshapecast_result_t;

//TODO: see if whether the system needs its own arena.

typedef struct {

    void *entity_a;
    void *entity_b;
    JPH_BodyID id_a;
    JPH_BodyID id_b;
    //TODO: Add manifold data here if the scene needs the contact point/normal
    vec3 contact_point; 

} joltphysics_collision_event_t;

typedef struct {
    joltphysics_collision_event_t *events;
    u32 count;
    u32 capacity;
} joltphysics_event_queue_t;

typedef struct {
    JobSystemThreadPoolConfig config;
    JPH_JobSystem *jobsystem;
    JPH_ObjectLayerPairFilter *objectlayerpairfilter_table;
    JPH_BroadPhaseLayerInterface *broadphaselayerinterface_table;
    JPH_PhysicsSystemSettings systemsettings;
    JPH_ObjectVsBroadPhaseLayerFilter *objectvsbroadphaselayerfilter;
    JPH_PhysicsSystem *physics_system;
    JPH_BodyInterface *bodyinterface;
    JPH_TempAllocator* temp_allocator;
    struct {
        bool rules_configured;
#ifdef DEBUG
        jolt_debugrenderer_t *debugrenderer;
#endif
    } internal;
} joltphysics_t;

global joltphysics_t *global_joltphysics_instance = NULL;

#define MAX_COLLISION_INTERACTABILITY_ENTRIES       32 

typedef enum {
    JOLT_BPL_EDITOR_ONLY     = 0,
    JOLT_BPL_STATIC          = 1,
    JOLT_BPL_DYNAMIC         = 2,
    JOLT_BPL_COUNT
} jolt_broadphase_layer_types;

_Static_assert(JOLT_BPL_COUNT < UINT8_MAX, "jolt_broadphase_layer_types aka JPH_Broadphase_layer is a u8 type, can only accomadate max value of 255");


typedef struct {
    u16 objectlayer_type;
    u16 broadphase_type;
} collision_objectlayer_broadphase_config_t;

typedef struct {

    struct {
        u8 count;
        struct objectlayer2broadphase_1to1mapping {
            u32 objectlayer;
            JPH_BroadPhaseLayer broadphaselayer;
        } *data;
    } objectlayer2broadphase_1to1mappings;

    struct {
        u8 count;
        struct objectlayer2objectlayer_collision_mapping {
            u32 objectlayer_1;
            u32 objectlayer_2;
        } *data;
    } objectlayer2objectlayer_collision_mappings;

} joltphysics_rules_config_t;


joltphysics_t *                joltphysics_init(arena_t *const arena);
void                                joltphysics_set_interaction_rules(
                                        joltphysics_t *const self, 
                                        const joltphysics_rules_config_t config
                                    );
void                                joltphysics_start_simulation(joltphysics_t *self);

void                                joltphysics_update(joltphysics_t *self, const f32 dt);

joltraycast_result_t                joltphysics_raycast(const vec3f_t ray_pos, const vec3f_t dir, const JPH_ObjectLayerFilter *objectlayer_filer, const JPH_BodyFilter* bodyFilter);
joltraycast_results_t               joltphysics_raycastall(const vec3f_t ray_pos, const vec3f_t dir, const JPH_ObjectLayerFilter *objectlayer_filter);
joltshapecast_result_t             joltphysics_capsule_shapecast(const vec3f_t ray_pos, const vec3f_t dir, const f32 radius, const f32 halfheight, const JPH_ObjectLayerFilter* objectlayer_filter);
joltshapecast_result_t             joltphysics_sphere_shapecast(const vec3f_t ray_pos, const vec3f_t dir, const f32 radius, const JPH_ObjectLayerFilter *objectlayer_filter);

void                           joltphysics_destroy(joltphysics_t *self);

void                           joltphysics_character_destroy(JPH_CharacterVirtual *character);
void                           joltphysics_body_destroy(JPH_BodyID body_id);


#ifndef IGNORE_JOLT_WRAPPER_IMPLEMENTATION

INTERNAL void joltphysics__internal__tracefunc(const char* message)
{
    fprintf(stderr, "%s", message);
}

INTERNAL bool joltphysics__internal__assertfailurefunc(const char* expression, const char* message, const char* file, uint32_t line)
{
    fprintf(stderr, "== Failure in jolt physics =================\n");
    fprintf(stderr, "Expression = %s\nMessage = %s\n", expression, message);
    fprintf(stderr, "Failed at line number %i in file %s\n", line, file);
    fprintf(stderr, "============================================\n");

    eprint("Failure in jolt - check above for more details");
    return false;
}

joltphysics_t * joltphysics_init(arena_t * const arena)
{
    ASSERT(global_joltphysics_instance == NULL);
    ASSERT(arena);
    joltphysics_t output = {
        .internal = {
            .rules_configured = false
        },
    };

    if (!JPH_Init()) {
        eprint("jolt failed to initalize");
    }

    JPH_SetTraceHandler(joltphysics__internal__tracefunc);
    JPH_SetAssertFailureHandler(joltphysics__internal__assertfailurefunc);

    output.jobsystem = JPH_JobSystemThreadPool_Create(&(JobSystemThreadPoolConfig) {
        .maxJobs = 2048,
        .maxBarriers = 8,
        .numThreads = -1
    });

    // Create temp allocator with 16MB buffer
    output.temp_allocator = JPH_TempAllocator_Create(16 * 1024 * 1024);

    //NOTE: not used in example why ?
    //JPH_JobSystemCallback_Create(const JPH_JobSystemConfig* config);

    global_joltphysics_instance = mem_init(&output, sizeof(joltphysics_t));


    return global_joltphysics_instance;
}

#if 0
void joltphysics_set_interaction_rules(joltphysics_t * const self, const joltphysics_rules_config_t config)
{
    ASSERT(config.count < MAX_COLLISION_INTERACTABILITY_ENTRIES);

    u16 max_objectlayer_type = 0;
    for (u32 i = 0; i < config.count; i++) {
        for (u8 j = 0; j < 2; j++) {
            if (config.data[i][j].objectlayer_type > max_objectlayer_type)
                max_objectlayer_type = config.data[i][j].objectlayer_type;
        }
    }

    JPH_ObjectLayerPairFilter* objectLayerPairFilterTable = JPH_ObjectLayerPairFilterTable_Create(max_objectlayer_type + 1);

    struct {
        bool is_occupied;
        collision_objectlayer_broadphase_config_t config;
    } objectlayer_configs[MAX_COLLISION_INTERACTABILITY_ENTRIES] = {0};

#ifdef DEBUG
    u8 objectlayer_count = 1; //NOTE: to include the JOLT_EDITOR_ONLY for proxy colliders
#else
    u8 objectlayer_count = 0;
#endif

    bool broadphase_types[MAX_COLLISION_INTERACTABILITY_ENTRIES] = {0};
    u8 broadphase_count = 0;

    for (u32 index = 0; index < config.count; index++)
    {
        JPH_ObjectLayerPairFilterTable_EnableCollision(
                objectLayerPairFilterTable, 
                config.data[index][0].objectlayer_type, 
                config.data[index][1].objectlayer_type);

        if (config.data[index][0].objectlayer_type != config.data[index][1].objectlayer_type)
            JPH_ObjectLayerPairFilterTable_EnableCollision(
                    objectLayerPairFilterTable, 
                    config.data[index][1].objectlayer_type, 
                    config.data[index][0].objectlayer_type);

        for (u8 objectlayer_config_index = 0; objectlayer_config_index < 2; objectlayer_config_index++)
        {
            const u16 config_object_type = config.data[index][objectlayer_config_index].objectlayer_type;
            if(config_object_type == 0) eprint("Value '0' is reserved for in engine object layer type.");

            const u16 config_broadphase_type = config.data[index][objectlayer_config_index].broadphase_type;
            const bool same_broadphase = objectlayer_configs[config_object_type].config.broadphase_type == config_broadphase_type;

            if (objectlayer_configs[config_object_type].is_occupied && same_broadphase)
                continue;

            if (objectlayer_configs[config_object_type].is_occupied && !same_broadphase)
                eprint("Broadphase mismatch - check the registeration again");

            objectlayer_configs[config_object_type].is_occupied = true;
            objectlayer_configs[config_object_type].config = config.data[index][objectlayer_config_index];
            objectlayer_count++;

            if (broadphase_types[config_broadphase_type])
                continue;

            broadphase_types[config_broadphase_type] = true;
            broadphase_count++;
        }
    }

    JPH_BroadPhaseLayerInterface* router = JPH_BroadPhaseLayerInterfaceTable_Create(objectlayer_count, broadphase_count);
    for (u8 index = 0; index < objectlayer_count; index++)
    {
        JPH_BroadPhaseLayerInterfaceTable_MapObjectToBroadPhaseLayer(
            router, 
            objectlayer_configs[index].config.objectlayer_type, 
            (JPH_BroadPhaseLayer)objectlayer_configs[index].config.broadphase_type
        );
    }

#ifdef DEBUG
    //NOTE: this is to create proxy colliders for editor use only
    JPH_BroadPhaseLayerInterfaceTable_MapObjectToBroadPhaseLayer(
        router,
        POGGEN_RESERVED_OBJECT_LAYER_TYPE,
        (JPH_BroadPhaseLayer)JOLT_BPL_STATIC
    );
#endif


    JPH_ObjectVsBroadPhaseLayerFilter* objectVsBroadPhaseLayerFilter = JPH_ObjectVsBroadPhaseLayerFilterTable_Create(
        router,
        broadphase_count, 
        objectLayerPairFilterTable, 
        objectlayer_count);

    self->objectvsbroadphaselayerfilter = objectVsBroadPhaseLayerFilter;
    self->objectlayerpairfilter_table = objectLayerPairFilterTable;
    self->broadphaselayerinterface_table = router;
    self->internal.rules_configured = true;
}
#endif

void joltphysics_destroy(joltphysics_t *self)
{
    JPH_Shutdown();
    JPH_JobSystem_Destroy(self->jobsystem);
    JPH_TempAllocator_Destroy(self->temp_allocator);

    mem_free(global_joltphysics_instance, sizeof(joltphysics_t));
    global_joltphysics_instance = NULL;

}

void joltphysics__internal_register_contact_listener(joltphysics_t * const self, const JPH_ContactListener_Procs listeners)
{
    JPH_ContactListener_SetProcs(&listeners);
    JPH_ContactListener* listener = JPH_ContactListener_Create(NULL);
    JPH_PhysicsSystem_SetContactListener(self->physics_system, listener);
}

void joltphysics__internal_on_contact_added(void* userData, const JPH_Body* b1, const JPH_Body* b2, const JPH_ContactManifold* m, JPH_ContactSettings* s) 
{
    joltphysics_t* sys = (joltphysics_t*)userData;
}

void joltphysics_start_simulation(joltphysics_t *self)
{
    if (!self->internal.rules_configured)
        eprint("physics system requires rules to be configured for starting simulation");

	self->systemsettings = (JPH_PhysicsSystemSettings){0};
	self->systemsettings.maxBodies = 65536;
	self->systemsettings.numBodyMutexes = 0;
	self->systemsettings.maxBodyPairs = 65536;
	self->systemsettings.maxContactConstraints = 4096;

	self->systemsettings.objectVsBroadPhaseLayerFilter  = self->objectvsbroadphaselayerfilter;
	self->systemsettings.broadPhaseLayerInterface       = self->broadphaselayerinterface_table;
	self->systemsettings.objectLayerPairFilter          = self->objectlayerpairfilter_table;

	self->physics_system    = JPH_PhysicsSystem_Create(&self->systemsettings);
	self->bodyinterface     = JPH_PhysicsSystem_GetBodyInterface(self->physics_system);

    JPH_PhysicsSystem_SetPhysicsSettings(
        self->physics_system, 
        &(JPH_PhysicsSettings) {
            .numVelocitySteps       = 10,
            .numPositionSteps       = 2,
            .allowSleeping          = true,
            .baumgarte              = 0.001f,
            .penetrationSlop        = 0.005f,
            .maxPenetrationDistance = 1.0f,
            .useLargeIslandSplitter = true,
            .speculativeContactDistance = 0.05f,
        }
    );

#if 0
    joltphysics__internal_register_contact_listener(
        self, 
        (JPH_ContactListener_Procs ) {
            .OnContactAdded = joltphysics__internal_on_contact_added,
            .OnContactPersisted = NULL,
            .OnContactRemoved = NULL,
            .OnContactValidate = NULL
        }
    );
#endif
}

void joltphysics_update(joltphysics_t *self, const f32 dt) {

    JPH_PhysicsSystem_Update2(self->physics_system, dt, 1, self->temp_allocator, self->jobsystem);
}

void joltphysics_character_destroy(JPH_CharacterVirtual *const character)
{
    JPH_CharacterBase_Destroy((JPH_CharacterBase *)character);
}

void joltphysics_body_destroy(const JPH_BodyID body_id)
{
    JPH_BodyInterface_RemoveAndDestroyBody(
        global_joltphysics_instance->bodyinterface,
        body_id);
}

INTERNAL void jph_narrowphasequery_castray3__internal__callback(void* context, const JPH_RayCastResult* result)
{
    joltraycast_results_t *const list = context;

    if (list->count == ARRAY_LEN(list->results)) 
        return;

    list->results[list->count] = *result;
    list->count++;
}

joltraycast_results_t joltphysics_raycastall(const vec3f_t ray_pos, const vec3f_t dir, const JPH_ObjectLayerFilter *objectlayer_filter)
{
    ASSERT(global_joltphysics_instance);
    const JPH_NarrowPhaseQuery *const npq = JPH_PhysicsSystem_GetNarrowPhaseQuery(global_joltphysics_instance->physics_system);
    joltraycast_results_t list = {0};
    JPH_RayCastSettings rayCastSettings = {0};
    JPH_NarrowPhaseQuery_CastRay3(
        npq,
        (JPH_Vec3 *)&ray_pos,
        (JPH_Vec3 *)&dir,
        &rayCastSettings,
        JPH_CollisionCollectorType_AllHitSorted,
        jph_narrowphasequery_castray3__internal__callback,
        &list,
        NULL,
        objectlayer_filter,
        NULL,
        NULL
    );
    return list;
}

joltraycast_result_t joltphysics_raycast(const vec3f_t ray_pos, const vec3f_t dir, const JPH_ObjectLayerFilter *objectlayer_filer, const JPH_BodyFilter* bodyFilter)
{
    ASSERT(global_joltphysics_instance);
    const JPH_NarrowPhaseQuery *const npq = JPH_PhysicsSystem_GetNarrowPhaseQuery(global_joltphysics_instance->physics_system);
    JPH_RayCastResult hit = {0};
    if (JPH_NarrowPhaseQuery_CastRay(npq, (JPH_Vec3 *)&ray_pos, (JPH_Vec3 *)&dir, &hit, NULL, objectlayer_filer, bodyFilter)) {

        JPH_Vec3 hit_position = {0};
        JPH_RayCast_GetPointOnRay((JPH_Vec3 *)&ray_pos, (JPH_Vec3 *)&dir, hit.fraction, &hit_position);

        return (joltraycast_result_t){
            .is_hit     = true,
            .result     = hit,
            .hitposition = *(vec3s *)&hit_position
        };
    }
    return (joltraycast_result_t){0};
}

void joltphysics_shapecast__internal__JPH_CastShapeCollectorCallback(void* context, const JPH_ShapeCastResult* result)
{
    *(JPH_ShapeCastResult *)context = *result;
}

joltshapecast_result_t joltphysics_capsule_shapecast(const vec3f_t ray_pos, const vec3f_t dir, const f32 radius, const f32 halfheight, const JPH_ObjectLayerFilter* objectlayer_filter)
{
    ASSERT(global_joltphysics_instance);
    const JPH_NarrowPhaseQuery *const npq   = JPH_PhysicsSystem_GetNarrowPhaseQuery(global_joltphysics_instance->physics_system);
    const matrix4f_t worldtransform = glms_translate_make(ray_pos);
    JPH_ShapeCastSettings setting; 
    JPH_ShapeCastSettings_Init(&setting);
    setting.useShrunkenShapeAndConvexRadius = true;

    JPH_Shape *castshape = (JPH_Shape *)JPH_CapsuleShape_Create(halfheight, radius);
    JPH_ShapeCastResult result = {0};

    const bool hit = JPH_NarrowPhaseQuery_CastShape2(
        npq,
        castshape,
        (JPH_Mat4 *)&worldtransform, 
        (JPH_Vec3 *)&dir,
        &setting,
        &(JPH_Vec3){0},
        JPH_CollisionCollectorType_ClosestHit,
        joltphysics_shapecast__internal__JPH_CastShapeCollectorCallback, 
        &result,
        NULL,//const JPH_BroadPhaseLayerFilter* broadPhaseLayerFilter,
        objectlayer_filter,
        NULL,//const JPH_BodyFilter* bodyFilter,
        NULL //const JPH_ShapeFilter* shapeFilter);
    );

    JPH_Vec3 hit_position = {0};
    vec3s hit_normal = {0};
    if (hit) 
    {
        JPH_RayCast_GetPointOnRay((JPH_Vec3 *)&ray_pos, (JPH_Vec3 *)&dir, result.fraction, &hit_position);
        hit_normal = glms_vec3_normalize(glms_vec3_negate((*(vec3s *)&result.penetrationAxis)));
#if 0
        if (!global_workbench->disable_joltrenderer)
        {
            const matrix4f_t transform = glms_translate_make(*(vec3s *)&hit_position);
            JPH_Shape_Draw(
                castshape,
                global_workbench->joltrenderer->handle, 
                (JPH_Mat4 *)&transform,
                &(JPH_Vec3){ 1.0f, 1.0f, 1.0f }, 
                0x00ff00ff,
                false, 
                false
            );
        }
#endif
    }
    JPH_Shape_Destroy(castshape);

    return (joltshapecast_result_t){
        .is_hit = hit,
        .result = result,
        .hitposition = *(vec3s *)&hit_position,
        .hitnormal = hit_normal,
    };
}


joltshapecast_result_t joltphysics_sphere_shapecast(const vec3f_t ray_pos, const vec3f_t dir, const f32 radius, const JPH_ObjectLayerFilter *objectlayer_filter)
{
    ASSERT(global_joltphysics_instance);
    const JPH_NarrowPhaseQuery *const npq   = JPH_PhysicsSystem_GetNarrowPhaseQuery(global_joltphysics_instance->physics_system);
    const matrix4f_t worldtransform = glms_translate_make(ray_pos);
    JPH_ShapeCastSettings setting; 
    JPH_ShapeCastSettings_Init(&setting);
    setting.useShrunkenShapeAndConvexRadius = true;

    JPH_Shape *castshape = (JPH_Shape *)JPH_SphereShape_Create(radius);
    JPH_ShapeCastResult result = {0};

    const bool hit = JPH_NarrowPhaseQuery_CastShape2(
        npq,
        castshape,
        (JPH_Mat4 *)&worldtransform, 
        (JPH_Vec3 *)&dir,
        &setting,
        &(JPH_Vec3){0},
        JPH_CollisionCollectorType_ClosestHit,
        joltphysics_shapecast__internal__JPH_CastShapeCollectorCallback, 
        &result,
        NULL,//const JPH_BroadPhaseLayerFilter* broadPhaseLayerFilter,
        objectlayer_filter,
        NULL,//const JPH_BodyFilter* bodyFilter,
        NULL //const JPH_ShapeFilter* shapeFilter);
    );

    JPH_Vec3 hit_position = {0};
    vec3s hit_normal = {0};
    if (hit) 
    {
        hit_position = result.contactPointOn1;
        hit_normal = glms_vec3_normalize(glms_vec3_negate((*(vec3s *)&result.penetrationAxis)));
#if 0
        if (!global_workbench->disable_joltrenderer)
        {
            const matrix4f_t transform = glms_translate_make(*(vec3s *)&hit_position);
            JPH_Shape_Draw(
                castshape,
                global_workbench->joltrenderer->handle, 
                (JPH_Mat4 *)&transform,
                &(JPH_Vec3){ 1.0f, 1.0f, 1.0f }, 
                0x00ff00ff,
                false, 
                false
            );
        }
#endif
    }
    JPH_Shape_Destroy(castshape);

    return (joltshapecast_result_t){
        .is_hit = hit,
        .result = result,
        .hitposition = *(vec3s *)&hit_position,
        .hitnormal = hit_normal,
    };
}

void joltphysics_set_interaction_rules(joltphysics_t *const self, const joltphysics_rules_config_t config)
{
    ASSERT(config.objectlayer2broadphase_1to1mappings.count);
    ASSERT(config.objectlayer2objectlayer_collision_mappings.count);

    const u32 objectlayer_max_value     = config.objectlayer2broadphase_1to1mappings.count + 1;
    const u8 broadphase_count           = JOLT_BPL_COUNT;

    JPH_BroadPhaseLayerInterface *router = JPH_BroadPhaseLayerInterfaceTable_Create(objectlayer_max_value, broadphase_count);
    for (u32 ol2bp_mapping_idx = 0; ol2bp_mapping_idx < config.objectlayer2broadphase_1to1mappings.count; ol2bp_mapping_idx++)
    {
        if (config.objectlayer2broadphase_1to1mappings.data[ol2bp_mapping_idx].objectlayer == POGGEN_RESERVED_OBJECT_LAYER_TYPE) {
            eprint("object layer '0' is reserved for engine editor, change it");
        }

        if(config.objectlayer2broadphase_1to1mappings.data[ol2bp_mapping_idx].objectlayer >= objectlayer_max_value) {
            eprint("object layer '%i' found, value cant exceed past '%i'", config.objectlayer2broadphase_1to1mappings.data[ol2bp_mapping_idx].objectlayer, objectlayer_max_value);
        }

        JPH_BroadPhaseLayerInterfaceTable_MapObjectToBroadPhaseLayer(
            router, 
            config.objectlayer2broadphase_1to1mappings.data[ol2bp_mapping_idx].objectlayer, 
            config.objectlayer2broadphase_1to1mappings.data[ol2bp_mapping_idx].broadphaselayer
        );
    }

#ifdef DEBUG
    //NOTE: this is to create proxy colliders for editor use only
    JPH_BroadPhaseLayerInterfaceTable_MapObjectToBroadPhaseLayer(
        router,
        POGGEN_RESERVED_OBJECT_LAYER_TYPE,
        JOLT_BPL_EDITOR_ONLY
    );
#endif

    JPH_ObjectLayerPairFilter *objectLayerPairFilterTable = JPH_ObjectLayerPairFilterTable_Create(objectlayer_max_value);
    for (u32 collision_mapping_idx = 0; collision_mapping_idx < config.objectlayer2objectlayer_collision_mappings.count; collision_mapping_idx++)
    {
        JPH_ObjectLayerPairFilterTable_EnableCollision(
            objectLayerPairFilterTable, 
            config.objectlayer2objectlayer_collision_mappings.data[collision_mapping_idx].objectlayer_1,
            config.objectlayer2objectlayer_collision_mappings.data[collision_mapping_idx].objectlayer_2);
    }

    JPH_ObjectVsBroadPhaseLayerFilter *objectVsBroadPhaseLayerFilter = JPH_ObjectVsBroadPhaseLayerFilterTable_Create(
        router,
        broadphase_count, 
        objectLayerPairFilterTable, 
        objectlayer_max_value);

    self->objectvsbroadphaselayerfilter     = objectVsBroadPhaseLayerFilter;
    self->objectlayerpairfilter_table       = objectLayerPairFilterTable;
    self->broadphaselayerinterface_table    = router;
    self->internal.rules_configured         = true;
}

#endif
