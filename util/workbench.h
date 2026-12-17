#pragma once
#include <poglib/poggen.h>
#include <poglib/ecs.h>

#include "./workbench/common.h"
#include "./workbench/workbench-grid.h"
#include "SDL2/SDL_scancode.h"
#include "poglib/ecs/component/types.h"
#include "poglib/physics/jolt-debugrenderer.h"
#include "poglib/util/workbench/workbench-editor.h"

workbench_t *   workbench_init(arena_t *const arena);
void            workbench_ecs_populate_entities(void);
void            workbench_update(const f32 dt);
void            workbench_render(void);
void                workbench_draw_sphere(const vec3s position, const f32 radius, const vec4s color, const bool persist);
void                workbench_draw_line(const vec3s startpos, const vec3s endpos, const vec4s startcolor, const vec4s endcolor, const bool persist);
void                workbench_toggle(void);
void            workbench_destroy(void);


#define WORKBENCH_CAMERA_DEFAULT_POSITION (vec3f_t){0.f, 0.f, 10.f}
#define WORKBENCH_CAMERA_DEFAULT_ROTATION (vec2f_t){0}

INTERNAL void workbench__internal__show_colliders(workbench_t *const self);
INTERNAL void workbench__internal__reload_shader(const u32 shader_asset_id);

INTERNAL void workbench__internal__worldcamera_input_handler(ecs_component_input_state_t *const state, const u16 bitmask, const f32 dt)
{

    //NOTE: zoom_in, zoom_out and panning wont work for oribiting camera since the cameras position is overwritten by the offset logic 
    //in the camera system - just an FYI

    const bool drag_look    = bitmask & (1 << WORKBENCH_ACTION_TYPE_MOUSE_LEFT_CLICK_DRAG);
    const bool panning      = bitmask & (1 << WORKBENCH_ACTION_TYPE_MOUSE_MIDDLE_CLICK_DRAG);
    const bool zoom_in      = bitmask & (1 << WORKBENCH_ACTION_TYPE_CAMERA_ZOOM_IN);
    const bool zoom_out     = bitmask & (1 << WORKBENCH_ACTION_TYPE_CAMERA_ZOOM_OUT);
    const bool highsens     = bitmask & (1 << WORKBENCH_ACTION_TYPE_MOUSE_HIGHER_SENS);

    const f32 drag_sensitivity      = 0.3f;
    const f32 zoom_sensitivity      = !highsens ? 50.0f : 500.f;
    f32 z_offset                    = 0.f;
    const vec2i_t mouse_rel         = window_mouse_get_relative_position(global_window);

    if (panning) {
        const f32 pane_sensitivity = highsens ? 20.f : 2.f;
        const vec2s mouse_rel_offset = (vec2s) { 
            (f32)mouse_rel.x * pane_sensitivity * -1.f * dt,
            (f32)mouse_rel.y * pane_sensitivity * dt
        };
        state->current_position = glms_vec3_add(
            state->current_position, 
            glms_vec3_add(
                glms_vec3_scale(state->right,   mouse_rel_offset.x),
                glms_vec3_scale(state->up,      mouse_rel_offset.y)
            )
        );
        return;
    }

    //NOTE: Zoom in and out
    {
        if (zoom_in)                z_offset = 1.f * zoom_sensitivity * dt;
        if (zoom_out)               z_offset = -1.f * zoom_sensitivity * dt;

        if (zoom_in || zoom_out)
        {
            ecs_component_camera_t *const camera_cmp = ecs_entity_query_components(
                global_ecs, global_workbench->world_camera.entity_id, ECS_CMP_CAMERA
            ).entity_cmp_data[ECS_CMP_CAMERA_IDX];

            if (camera_cmp->mode == ECS_CMP_CAMERA_MODE_ORBIT_FOLLOW) 
            {
                ecs_component_transform_t *target_transform = ecs_entity_query_components(
                    global_ecs, camera_cmp->follow.track_entity_id, ECS_CMP_TRANSFORM
                ).entity_cmp_data[ECS_CMP_TRANSFORM_IDX];

                ecs_component_transform_t *const camera_transform = ecs_entity_query_components(
                    global_ecs, global_workbench->world_camera.entity_id, ECS_CMP_TRANSFORM
                ).entity_cmp_data[ECS_CMP_TRANSFORM_IDX];

                const f32 distance = glms_vec3_distance(target_transform->position, camera_transform->position);
                if (distance > 2.f || zoom_out) {
                    camera_cmp->follow.orbit_radius += z_offset;
                    state->current_position = glms_vec3_add(state->current_position, glms_vec3_scale(state->front, z_offset));
                }

            } else {

                state->current_position = glms_vec3_add(state->current_position, glms_vec3_scale(state->front, z_offset));
            }
        }
    }


    if (drag_look) {

        static f32 pitch    = 0.f; 
        static f32 yaw      = 0.f;

        const vec2f_t mouse_delta = {
            .x = radians((f32)mouse_rel.x * drag_sensitivity),
            .y = radians((f32)mouse_rel.y * drag_sensitivity),
        };

        pitch   += mouse_delta.y;
        yaw     += mouse_delta.x;

        pitch = glm_clamp(pitch, radians(-89), radians(89));

        const versors pitch_quat = glms_quatv(pitch, (vec3s){-1.f, 0.f, 0.f});
        const versors yaw_quat = glms_quatv(yaw, (vec3s){0.f, -1.f, 0.f});

        state->current_orientation = glms_quat_mul(yaw_quat, pitch_quat);
    }

#if 0
    printf("front       ");glms_vec3_print(state->front, stdout);
    printf("right       ");glms_vec3_print(state->right, stdout);
    printf("up          ");glms_vec3_print(state->up, stdout);
    printf("orientation ");glms_versor_print(state->current_orientation, stdout);
#endif

}

INTERNAL void workbench__internal__ecs_create_world_camera(workbench_t *const self)
{
    const u32 world_camera_entity_id  = ecs_entity_add(
        global_ecs,
        (ecs_componentbundle_t) {
            .signature = ECS_CMP_TRANSFORM | ECS_CMP_CAMERA | ECS_CMP_INPUT,
            .component = {
                [ECS_CMP_TRANSFORM_IDX].transform = (ecs_component_transform_t){
                    .orientation = GLMS_QUAT_IDENTITY_INIT,
                    .source = ECS_CMP_TRANSFORM_SOURCE_INPUT,
                },
                [ECS_CMP_CAMERA_IDX].camera = (ecs_component_camera_t){
                    .camera = glcamera_perspective((vec3f_t){2.0f, 4.f, -4.0f}, (vec2f_t){-0.32f, 1.59f}, 45),
                    .mode = ECS_CMP_CAMERA_MODE_FREE_FLY,
                },
                [ECS_CMP_INPUT_IDX].input = (ecs_component_input_t ){
                    .input_behavior = workbench__internal__worldcamera_input_handler
                }
            }
        }
    );
    ASSERT(world_camera_entity_id == WORKBENCH_RESERVED_ENTITY_ID_WORLDCAMERA);

    const ecs_entity_query_t view = ecs_entity_query_components(global_ecs, world_camera_entity_id, ECS_CMP_CAMERA);
    ASSERT(view.entity_cmp_data[ECS_CMP_CAMERA_IDX]);
    self->world_camera.handle       = &((ecs_component_camera_t *)view.entity_cmp_data[ECS_CMP_CAMERA_IDX])->camera;
    self->world_camera.entity_id    = world_camera_entity_id;

    ecs_patch_entity(
        global_ecs, 
        world_camera_entity_id, 
        (ecs_cmp_patch_payload_t) {
            .patch_type = ECS_PATCH_CMP_ACTIVE_FIELD,
            .is_active = false,
            .signature = ECS_CMP_TRANSFORM
        }
    );
}

void workbench_ecs_populate_entities(void)
{
    ASSERT(global_workbench);
    ASSERT(global_ecs);
    workbench__internal__ecs_create_world_camera(global_workbench);
}

workbench_t * workbench_init(arena_t *const arena)
{
    ASSERT(global_engine);
    ASSERT(!global_workbench);

    assetmanager_t *const assetmanager = &global_engine->systems.assets;

    assetmanager_load_all_primitives(&global_engine->systems.assets);

    workbench_t workbench = {
        .is_active = false,
        .disable_joltrenderer = true,
        .persist_rendercommands = list_init(rendercommand_t, arena),
        .renderqueue = renderqueue_init(),
        .shader = glshader_init(
            str(POGLIB_ROOT_DIR"/util/workbench/workbench-shader.vs"), 
            str(POGLIB_ROOT_DIR"/util/workbench/workbench-shader.fs"),
            (gluniform_registry_t){
                .count = 5,
                .data = {
                    [0] = {
                        .name = str_lit("view"),
                        .type = GL_UNIFORM_TYPE_MATRIX4F
                    },
                    [1] = {
                        .name = str_lit("projection"),
                        .type = GL_UNIFORM_TYPE_MATRIX4F
                    },
                    [2] = {
                        .name = str_lit("transform"),
                        .type = GL_UNIFORM_TYPE_MATRIX4F
                    },
                    [3] = {
                        .name = str_lit("color"),
                        .type = GL_UNIFORM_TYPE_VEC4F
                    },
                    [4] = {
                        .name = str_lit("cameraPos"),
                        .type = GL_UNIFORM_TYPE_VEC3F
                    }
                }
            },
            arena
        ),
        .primitives = {
            .mesh_shader_id = assetmanager_load_glsl_shader(
                assetmanager,
            #if MODERN_OPENGL_SUPPORTED_PLATFORM
                str(POGLIB_ROOT_DIR"/pipeline/render/shader/instance-vtx.glsl"),
                str(POGLIB_ROOT_DIR"/pipeline/render/shader/instance-frag.glsl"),
            #else
                str(POGLIB_ROOT_DIR"/pipeline/render/shader/instance-vtx.410.glsl"),
                str(POGLIB_ROOT_DIR"/pipeline/render/shader/instance-frag.410.glsl"),
            #endif
                (gluniform_registry_t){ 
                    .count = 3,
                    .data = {
                        [0] = {
                            .name = str_lit("projection"),
                            .type = GL_UNIFORM_TYPE_MATRIX4F
                        },
                        [1] = {
                            .name = str_lit("view"),
                            .type = GL_UNIFORM_TYPE_MATRIX4F
                        },
                        [2] = {
                            .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_TEXTURE_AVAILABILITY],
                            .type = GL_UNIFORM_TYPE_F32
                        },
                    }
                }
            ),
            .line_shader_id = assetmanager_load_glsl_shader(
                assetmanager,
                str(POGLIB_ROOT_DIR"/pipeline/render/shader/instance-line-vtx.glsl"),
                str(POGLIB_ROOT_DIR"/pipeline/render/shader/instance-line-frag.glsl"),
                (gluniform_registry_t){ 
                    .count = 2,
                    .data = {
                        [0] = {
                            .name = str_lit("projection"),
                            .type = GL_UNIFORM_TYPE_MATRIX4F
                        },
                        [1] = {
                            .name = str_lit("view"),
                            .type = GL_UNIFORM_TYPE_MATRIX4F
                        },
                    }
                }
            ),
            //.atlas_id = assetmanager_load_spriteatlas(assetmanager, str(POGLIB_ROOT_DIR"/res/sprites/prototype.png"), 8, 4),
            .atlas_id = assetmanager_load_spriteatlas(assetmanager, str(POGLIB_ROOT_DIR"/res/sprites/kenny-prototype-atlas.png"), 16, 5), 
        },
        .player_camera_position = vec3f(0.f),
        .render_config = {
            .wireframe_mode = false
        },
        .world_camera = {0},
        .gui = {
            .handle = gui_init(
                arena, 
                (ui_region_t) {
                    .cursor = {0},
                    .width = global_window->width, 
                    .height = global_window->height
            }),
            .enable = true
        },
        .editor = {
            .workbench_editor_action_history = stack_init(100, workbench_editor_ecs_action_t, arena),
        },
        .audio = {
            .mute_sound = true,
            .original_volume = ma_engine_get_volume(&global_audio_engine),
        },
        .commandregistry = (commandregistry_t){
            .count = WORKBENCH_ACTION_TYPE_COUNT,
            .registry = {
                [WORKBENCH_ACTION_TYPE_MOUSE_LEFT_CLICK_DRAG] = {
                    .type = COMMANDINPUTKEY_TYPE_MOUSE,
                    .sdl_mouse = {
                        .key        = SDL_MOUSEBUTTON_LEFT,
                        .trigger    = SDL_MOUSESTATE_DRAG,
                    }
                },
                [WORKBENCH_ACTION_TYPE_MOUSE_MIDDLE_CLICK_DRAG] = {
                    .type = COMMANDINPUTKEY_TYPE_MOUSE,
                    .sdl_mouse = {
                        .key        = SDL_MOUSEBUTTON_MIDDLE,
                        .trigger    = SDL_MOUSESTATE_DRAG,
                    }
                },
                [WORKBENCH_ACTION_TYPE_MOUSE_KEYBOARD_UNSELECT_ENTITY] = {
                    .type = COMMANDINPUTKEY_TYPE_KEYBOARD,
                    .sdl_keyboard_key = {
                        .main       = SDL_SCANCODE_ESCAPE,
                        .trigger    = COMMANDINPUT_TRIGGER_TYPE_JUSTPRESSED
                    }
                },
                [WORKBENCH_ACTION_TYPE_MOUSE_LEFT_CLICK_JUST_CLICKED] = {
                    .type = COMMANDINPUTKEY_TYPE_MOUSE,
                    .sdl_mouse = {
                        .key        = SDL_MOUSEBUTTON_LEFT,
                        .trigger    = SDL_MOUSESTATE_JUST_PRESSED,
                    }
                },
                [WORKBENCH_ACTION_TYPE_CAMERA_ZOOM_IN] = {
                    .type = COMMANDINPUTKEY_TYPE_MOUSE,
                    .sdl_mouse.wheel = SDL_MOUSEWHEEL_UP,
                },
                [WORKBENCH_ACTION_TYPE_CAMERA_ZOOM_OUT] = {
                    .type = COMMANDINPUTKEY_TYPE_MOUSE,
                    .sdl_mouse.wheel = SDL_MOUSEWHEEL_DOWN,
                },
                [WORKBENCH_ACTION_TYPE_MOUSE_HIGHER_SENS] = {
                    .type = COMMANDINPUTKEY_TYPE_KEYBOARD,
                    .sdl_keyboard_key = {
                        .main = SDL_SCANCODE_LSHIFT,
                    },
                },
                [WORKBENCH_ACTION_TYPE_TOGGLE_WIREFRAME] = {
                    .type = COMMANDINPUTKEY_TYPE_KEYBOARD,
                    .sdl_keyboard_key = {
                        .main = SDL_SCANCODE_TAB,
                        .trigger = COMMANDINPUT_TRIGGER_TYPE_JUSTPRESSED
                    }
                },
                [WORKBENCH_ACTION_TYPE_MOUSE_ENTITY_SELECTION] = {
                    .type = COMMANDINPUTKEY_TYPE_MOUSE,
                    .sdl_mouse = {
                        .key = SDL_MOUSEBUTTON_RIGHT,
                        .trigger= SDL_MOUSESTATE_JUST_PRESSED,
                    },
                },
                [WORKBENCH_ACTION_TYPE_KEYBOARD_COPY_ENTITY] = {
                    .type = COMMANDINPUTKEY_TYPE_KEYBOARD,
                    .sdl_keyboard_key = {
                        .modifier = SDL_SCANCODE_LCTRL,
                        .main = SDL_SCANCODE_C,
                        .trigger = COMMANDINPUT_TRIGGER_TYPE_JUSTPRESSED
                    }
                },
                [WORKBENCH_ACTION_TYPE_KEYBOARD_PASTE_ENTITY] = {
                    .type = COMMANDINPUTKEY_TYPE_KEYBOARD,
                    .sdl_keyboard_key = {
                        .modifier = SDL_SCANCODE_LCTRL,
                        .main = SDL_SCANCODE_V,
                        .trigger = COMMANDINPUT_TRIGGER_TYPE_JUSTPRESSED
                    }
                },
                [WORKBENCH_ACTION_TYPE_KEYBOARD_DELETE_ENTITY] = {
                    .type = COMMANDINPUTKEY_TYPE_KEYBOARD,
                    .sdl_keyboard_key = {
                        .main = SDL_SCANCODE_DELETE,
                        .trigger = COMMANDINPUT_TRIGGER_TYPE_JUSTPRESSED
                    }
                },
                [WORKBENCH_ACTION_TYPE_UNDO] = {
                    .type = COMMANDINPUTKEY_TYPE_KEYBOARD,
                    .sdl_keyboard_key = {
                        .modifier   = SDL_SCANCODE_LCTRL,
                        .main       = SDL_SCANCODE_Z,
                        .trigger    = COMMANDINPUT_TRIGGER_TYPE_JUSTPRESSED
                    }
                },
                [WORKBENCH_ACTION_TYPE_SAVE] = {
                    .type = COMMANDINPUTKEY_TYPE_KEYBOARD,
                    .sdl_keyboard_key = {
                        .modifier   = SDL_SCANCODE_LCTRL,
                        .main       = SDL_SCANCODE_S,
                        .trigger    = COMMANDINPUT_TRIGGER_TYPE_JUSTPRESSED
                    }
                },
                [WORKBENCH_ACTION_TYPE_EXPORT_GLB] = {
                    .type = COMMANDINPUTKEY_TYPE_KEYBOARD,
                    .sdl_keyboard_key = {
                        .modifier   = SDL_SCANCODE_LCTRL,
                        .main       = SDL_SCANCODE_E,
                        .trigger    = COMMANDINPUT_TRIGGER_TYPE_JUSTPRESSED
                    }

                },
                [WORKBENCH_ACTION_TYPE_TOGGLE_JOLT_RENDERER] = {
                    .type = COMMANDINPUTKEY_TYPE_KEYBOARD | COMMANDINPUTKEY_TYPE_JOYSTICK,
                    .sdl_keyboard_key = {
                        .main = SDL_SCANCODE_J,
                        .trigger = COMMANDINPUT_TRIGGER_TYPE_JUSTPRESSED
                    },
                    .sdl_gamecontroller = {
                        .type = COMMANDINPUT_CONTROLLER_BUTTON,
                        .button = {
                            .trigger = COMMANDINPUT_TRIGGER_TYPE_JUSTPRESSED,
                            .data = SDL_CONTROLLER_BUTTON_BACK,
                        }
                    }
                },
                [WORKBENCH_ACTION_TYPE_CLEAR] = {
                    .type = COMMANDINPUTKEY_TYPE_KEYBOARD,
                    .sdl_keyboard_key = {
                        .main = SDL_SCANCODE_C,
                        .modifier = SDL_SCANCODE_LALT,
                        .trigger = COMMANDINPUT_TRIGGER_TYPE_JUSTPRESSED
                    }
                },
                [WORKBENCH_ACTION_TYPE_RELOAD_SHADER] = {
                    .type = COMMANDINPUTKEY_TYPE_KEYBOARD,
                    .sdl_keyboard_key = {
                        .main = SDL_SCANCODE_R,
                        .trigger = COMMANDINPUT_TRIGGER_TYPE_JUSTPRESSED
                    }
                }
            },
        },
    };

    global_workbench = arena_store(arena, &workbench, sizeof(workbench));

    workbench_ecs_populate_entities();

    if (global_workbench->audio.mute_sound) ma_engine_set_volume(&global_audio_engine, 0.f);

    global_workbench->joltrenderer = joltdebugrenderer_init(
        &global_workbench->renderqueue,
        (glshader_t *)assetmanager_get_assetresource(&global_engine->systems.assets, ASSET_TYPE_GLSL_SHADER, global_workbench->primitives.line_shader_id)
    );

    JPH_BodyFilter_SetProcs(&WORKBENCH_EDITOR__INTERNAL__EXCLUDE_ENTITIES_CONFIG);
    workbench_editor_exclude_body_ids_filter = JPH_BodyFilter_Create(NULL);

    return global_workbench;
}

INTERNAL matrix4f_t workbench__internal__get_camera_view(void)
{
    glcamera_t *camera = ecs_get_active_camera(global_ecs);
    return glcamera_getview(camera);
}


void workbench_destroy(void)
{
    ASSERT(global_workbench);
    workbench_t *self = global_workbench;

    glshader_destroy(&self->shader);
    gui_destroy(&self->gui.handle);

    joltdebugrenderer_destroy(self->joltrenderer);
    renderqueue_destroy(&self->renderqueue);

    global_workbench = NULL;
}

INTERNAL void workbench__internal__render_persistent_rendercommands(workbench_t *const self)
{
    list_iterator(&self->persist_rendercommands, iter)
    {
        const rendercommand_t *const rc = iter;
        renderqueue_pass_command(&self->renderqueue, *rc);
    }
}

void workbench_render(void)
{
    ASSERT(global_workbench);
    workbench_t *self = global_workbench;

    if (self->enable_collider) {
        workbench__internal__show_colliders(self);
    }

    workbench__internal__render_persistent_rendercommands(self);

    if (!self->is_active) {
        renderqueue_dispatch(&self->renderqueue);
        return;
    }

    if (!self->disable_grid) {
        workbench__internal_render_grid(
            &self->shader,
            workbench__internal__get_camera_view(),
            glms_perspective(
                radians(45), 
                global_engine->handle.app->window.aspect_ratio, 
                1.0f, 1000.0f),
            self->world_camera.handle->position
        );
    }

    workbench_editor_render();

    renderqueue_dispatch(&self->renderqueue);

}


void workbench_render_camera(
    const vec3f_t position,
    const versors orientation
) {
    ASSERT(global_workbench);
    renderqueue_t * const renderqueue = &global_workbench->renderqueue;
    const assetmanager_t * const assetmanager = &global_engine->systems.assets;
    const matrix4f_t perspective_projection  = glms_perspective(
        radians(45), 
        global_engine->handle.app->window.aspect_ratio, 
        1.0f, 
        10000.0f
    );


    gpu_asset_t *const asset = assetmanager_get_gpu_loaded_asset_async(assetmanager, 0);
    if(!asset) {
        return;
    }
    ASSERT(asset->meshes.count);

    rendercommand_t rendercommand = {
        .enable_wireframe = true,
        .vtx.data.primitive = asset->meshes.data[GL_MESH_PRIMITIVE_TYPE_CAMERA]->primitives[0],
        .instance = {
            .raw_data = &(rendercommand_instance_primitive_mesh_t) {
                .translation = { position.x, position.y, position.z, 0.f },
                .orientation = { orientation.x, orientation.y, orientation.z, orientation.w }, 
                .scale = vec4f(0.5f),
                .color = COLOR_GRAY,
            },
            .size = sizeof(rendercommand_instance_primitive_mesh_t)
        },
        .material = {
            .texture = {0},
            .shader = {
                .data = (glshader_t *)assetmanager_get_assetresource(assetmanager, ASSET_TYPE_GLSL_SHADER, global_workbench->primitives.mesh_shader_id),
                .uniforms = {
                    .count = 3,
                    .data = {
                       [0] = {
                           .name = str("projection"),
                           .value = perspective_projection
                       },
                       [1] = {
                           .name = str("view"),
                           .value = workbench__internal__get_camera_view()
                       },
                       [2] = {
                           .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_TEXTURE_AVAILABILITY],
                           .value.f32 = 0.f,
                       },
                       [3] = {
                           .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_CAMERA_POSITION],
                           .value.vec3 = global_workbench->world_camera.handle->position,
                       }
                    }
                }
            }
        },
    };

    renderqueue_pass_command(renderqueue, rendercommand);
}



void workbench_render_marker(
    const vec3f_t translation,
    const vec4f_t color
) {
    ASSERT(global_workbench);
    workbench_t *const self = global_workbench;
    renderqueue_t * const renderqueue = &self->renderqueue;
    const assetmanager_t * const assetmanager = &global_engine->systems.assets;
    const matrix4f_t perspective_projection  = glms_perspective(
        radians(45), 
        global_engine->handle.app->window.aspect_ratio, 
        1.0f, 
        10000.0f
    );

    spriteatlas_t *atlas = (spriteatlas_t *)assetmanager_get_assetresource(
        assetmanager, ASSET_TYPE_TEXTURE_SPRITE_ATLAS, self->primitives.atlas_id);


    gpu_asset_t * const asset = assetmanager_get_gpu_loaded_asset_async(assetmanager, 0);
    if(!asset) {
        return;
    }

    rendercommand_t rendercommand = {
        .enable_wireframe = self->render_config.wireframe_mode,
        .vtx.data.primitive = asset->meshes.data[0]->primitives[GL_MESH_PRIMITIVE_TYPE_CUBE],
        .instance = {
            .raw_data = &(rendercommand_instance_primitive_mesh_t) {
                .translation = { translation.x, translation.y, translation.z, 0.f },
                .scale = vec4f(0.05f),
                .orientation = {0.f, 0.f, 0.f, 1.f},
                .color = color,
                .uv = spriteatlas_get_sprite(atlas, 0),
            },
            .size = sizeof(rendercommand_instance_primitive_mesh_t)
        },
        .material = {
            .texture = {
                .count = 1,
                .items = {
                    [0] = (gltextureitem_t){
                        .type = GL_TEXTURE_TYPE_DEFAULT,
                        .tex_id = atlas->texture.id,
                    }
                }
            },
            .shader = {
                .data = (glshader_t *)assetmanager_get_assetresource(assetmanager, ASSET_TYPE_GLSL_SHADER, self->primitives.mesh_shader_id),
                .uniforms = {
                    .count = 3,
                    .data = {
                       [0] = {
                           .name = str("projection"),
                           .value = perspective_projection
                       },
                       [1] = {
                           .name = str("view"),
                           .value = workbench__internal__get_camera_view()
                       },
                       [2] = {
                           .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_TEXTURE_AVAILABILITY],
                           .value.f32 = 1.0f,
                       },
                       [3] = {
                           .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_CAMERA_POSITION],
                           .value.vec3 = global_workbench->world_camera.handle->position,
                       }
                    }
                }
            }
        },
    };

    renderqueue_pass_command(renderqueue, rendercommand);
}

void workbench_update(const f32 dt)
{
    if (!global_workbench->disable_joltrenderer)
        joltdebugrenderer_update(
            global_workbench->joltrenderer,
            ecs_get_active_camera(global_ecs),
            global_engine->handle.app->window.aspect_ratio
        );

    renderqueue_flush(&global_workbench->renderqueue);
    if (!global_workbench->is_active) return;

    const u32 bitmask = commandqueue_get_bitmask(&global_engine->systems.commandqueue);

    if (bitmask & (1 << WORKBENCH_ACTION_TYPE_MOUSE_ENTITY_SELECTION))          workbench_editor_select_closest_entity();
    if (bitmask & (1 << WORKBENCH_ACTION_TYPE_MOUSE_KEYBOARD_UNSELECT_ENTITY))  workbench_editor_savechanges();
    if (bitmask & (1 << WORKBENCH_ACTION_TYPE_TOGGLE_WIREFRAME))                global_workbench->render_config.wireframe_mode = !global_workbench->render_config.wireframe_mode;
    if (bitmask & (1 << WORKBENCH_ACTION_TYPE_KEYBOARD_COPY_ENTITY))            workbench_editor_copy_entity();
    if (bitmask & (1 << WORKBENCH_ACTION_TYPE_KEYBOARD_PASTE_ENTITY))           workbench_editor_paste_entity();
    if (bitmask & (1 << WORKBENCH_ACTION_TYPE_KEYBOARD_DELETE_ENTITY))          workbench_editor_delete_entity();
    if (bitmask & (1 << WORKBENCH_ACTION_TYPE_UNDO))                            workbench_editor_action_history_pop(global_workbench, global_ecs);
    if (bitmask & (1 << WORKBENCH_ACTION_TYPE_SAVE))                            workbench_editor_save_to_file(global_workbench, global_ecs);
    if (bitmask & (1 << WORKBENCH_ACTION_TYPE_EXPORT_GLB))                      workbench_editor_export_glb(global_ecs);
    if (bitmask & (1 << WORKBENCH_ACTION_TYPE_TOGGLE_JOLT_RENDERER)) {
        global_workbench->disable_joltrenderer = !global_workbench->disable_joltrenderer;
        logging("Joltrenderer `%s`", global_workbench->disable_joltrenderer ? "disabled" : "enabled");
    }

    if (bitmask & (1 << WORKBENCH_ACTION_TYPE_CLEAR)) {
        list_clear(&global_workbench->persist_rendercommands);
    }

    if (bitmask & (1 << WORKBENCH_ACTION_TYPE_RELOAD_SHADER)) {
        //FIXME: caching the shader for now - ideally its better to check which files were modified by comparing the 
        //modified timestamp to load timestamp and recompiling only those that were changed.
        const u32 test_shader_id = global_workbench->test.shader_id;
        workbench__internal__reload_shader(test_shader_id);
    }


    workbench_editor_update();
}


void workbench_toggle(void)
{
    ASSERT(global_workbench);
    workbench_t *self = global_workbench;

    self->is_active = !self->is_active;
    logging("Workbench toggled status %s", self->is_active ? "enabled" : "disabled");

    ecs_patch_entity(
        global_ecs,
        self->world_camera.entity_id, 
        (ecs_cmp_patch_payload_t){
            .patch_type = ECS_PATCH_CMP_ACTIVE_FIELD,
            .signature = ECS_CMP_CAMERA | ECS_CMP_INPUT | ECS_CMP_TRANSFORM,
            .is_active = self->is_active
        }
    );

    //NOTE: when you have someting selected and immedialty go to playmode - we want the entity unselected and saved if 
    //there were any changes done it
    if (!self->is_active)   workbench_editor_savechanges();

    ecs_set_active_camera(
        global_ecs,
        self->world_camera.entity_id
    );

    //FIXME: have the workbench keep its own commandqueue instead of using the engines
    poggen_update_commandqueue_registry(global_engine, self->commandregistry);
}

void workbench__internal__show_colliders(workbench_t *const self)
{
    ASSERT(global_engine);
    ASSERT(global_joltphysics_instance);

    if (!self->disable_joltrenderer)
        joltdebugrenderer_render_colliders(
            self->joltrenderer,
            global_joltphysics_instance->physics_system
        );

    self->enable_collider = !self->disable_joltrenderer && self->enable_collider;
}

//FIXME: persist doesnt work, also better to optimize this, instead of storing the rendercommmand 
//only hold the position, radisu and color instead
void workbench_draw_sphere(const vec3s position, const f32 radius, const vec4s color, const bool persist)
{
    const matrix4f_t perspective_projection  = glms_perspective(
        radians(45), 
        global_engine->handle.app->window.aspect_ratio, 
        1.0f, 
        10000.0f
    );
    const assetmanager_t *const assetmanager = &global_engine->systems.assets;

    gpu_asset_t *const asset = assetmanager_get_gpu_loaded_asset_async(assetmanager, 0);
    if(!asset) {
        return;
    }
    ASSERT(asset->meshes.count);

    const rendercommand_t command = {
        .enable_wireframe = true,
        .instance = (buffer_t){
            .raw_data = &(rendercommand_instance_primitive_mesh_t) {
                .translation = { position.x, position.y, position.z, 0.f },
                .orientation = GLMS_QUAT_IDENTITY_INIT, 
                .scale = vec4f(radius),
                .color = color,
            },
            .size = sizeof(rendercommand_instance_primitive_mesh_t)
        },
        .vtx = {
            .type = RENDERCOMMAND_VTX_TYPE_MESH,
            .data.primitive = asset->meshes.data[GL_MESH_PRIMITIVE_TYPE_SPHERE]->primitives[0],
        },
        .material = {
            .texture = {0},
            .shader = {
                .data = (glshader_t *)assetmanager_get_assetresource(assetmanager, ASSET_TYPE_GLSL_SHADER, global_workbench->primitives.mesh_shader_id),
                .uniforms = {
                    .count = 3,
                    .data = {
                       [0] = {
                           .name = str("projection"),
                           .value = perspective_projection
                       },
                       [1] = {
                           .name = str("view"),
                           .value = workbench__internal__get_camera_view()
                       },
                       [2] = {
                           .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_TEXTURE_AVAILABILITY],
                           .value.f32 = 0.f,
                       },
                       [3] = {
                           .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_CAMERA_POSITION],
                           .value.vec3 = global_workbench->world_camera.handle->position,
                       }
                    }
                }
            }
        }
    };

    renderqueue_pass_command(&global_workbench->renderqueue, command);

    if (persist) {
        list_append(&global_workbench->persist_rendercommands, command);
    }
}

void workbench_draw_capsule(const vec3s position, const versors orientation, const vec3s scale)
{
    const matrix4f_t perspective_projection  = glms_perspective(
        radians(45), 
        global_engine->handle.app->window.aspect_ratio, 
        1.0f, 
        10000.0f
    );
    const assetmanager_t *const assetmanager = &global_engine->systems.assets;

    gpu_asset_t *const asset = assetmanager_get_gpu_loaded_asset_async(assetmanager, 0);
    if(!asset) {
        return;
    }
    ASSERT(asset->meshes.count);

    renderqueue_pass_command(
        &global_workbench->renderqueue,
        (rendercommand_t) {
            .enable_wireframe = true,
            .instance = (buffer_t){
                .raw_data = &(rendercommand_instance_primitive_mesh_t) {
                    .translation = { position.x, position.y, position.z, 0.f },
                    .orientation = *(vec4s *)&orientation, 
                    .scale = glms_vec4(scale, 0.f),
                    .color = COLOR_BLUE,
                },
                .size = sizeof(rendercommand_instance_primitive_mesh_t)
            },
            .vtx = {
                .type = RENDERCOMMAND_VTX_TYPE_MESH,
                .data.primitive = asset->meshes.data[0]->primitives[GL_MESH_PRIMITIVE_TYPE_CAPSULE],
            },
            .material = {
                .texture = {0},
                .shader = {
                    .data = (glshader_t *)assetmanager_get_assetresource(assetmanager, ASSET_TYPE_GLSL_SHADER, global_workbench->primitives.mesh_shader_id),
                    .uniforms = {
                        .count = 3,
                        .data = {
                           [0] = {
                               .name = str("projection"),
                               .value = perspective_projection
                           },
                           [1] = {
                               .name = str("view"),
                               .value = workbench__internal__get_camera_view()
                           },
                           [2] = {
                               .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_TEXTURE_AVAILABILITY],
                               .value.f32 = 0.f,
                           },
                           [3] = {
                               .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_CAMERA_POSITION],
                               .value.vec3 = global_workbench->world_camera.handle->position,
                           },
                        }
                    }
                }
            }
        }
    );
}


void workbench_draw_line(const vec3s startpos, const vec3s endpos, const vec4s startcolor, const vec4s endcolor, const bool persist)
{
    const rendercommand_t command = {
        .material = {
            .shader = {
                .data = (glshader_t *)assetmanager_get_assetresource(&global_engine->systems.assets, ASSET_TYPE_GLSL_SHADER, global_workbench->primitives.line_shader_id),
                .uniforms = {
                    .count = 2,
                    .data = {
                        [0] = {
                            .name = str("projection"),
                            .value = glms_perspective(radians(45), global_engine->handle.app->window.aspect_ratio, 1.0f, 1000.0f),
                        },
                        [1] = {
                            .name = str("view"),
                            .value = glcamera_getview(ecs_get_active_camera(global_ecs)),
                        }
                    }
                }
            },
        },
        .vtx = {
            .type = RENDERCOMMAND_VTX_TYPE_LINE,
            .data.line = {
                .start  = startpos,
                .end    = endpos,
                .startcolor  = startcolor,
                .endcolor  = endcolor,
            },
        }
    };

    renderqueue_pass_command(&global_workbench->renderqueue, command);

    if (persist) {
        list_append(&global_workbench->persist_rendercommands, command);
    }
}



INTERNAL void workbench__internal__reload_shader(const u32 shader_asset_id)
{
    glshader_t *shader = (glshader_t *)assetmanager_get_assetresource(&global_engine->systems.assets, ASSET_TYPE_GLSL_SHADER, shader_asset_id);

    const str_t fg_filepath = shader->fg;
    const str_t vtx_filepath = shader->vs;

    const bool result = glshader_recompile_from_filepaths(shader, vtx_filepath, fg_filepath);
    if(result) {
        logging("Recompilation successfull\n");
    } else {
        logging("Recompilation failed\n");
    }
}

void workbench_draw_raycast(
    const vec3s start, 
    const vec4s start_color,
    const vec3s end, 
    const vec4s end_color,
    const f32 sphere_radius)
{
    workbench_draw_sphere(start, sphere_radius, start_color, false);
    workbench_draw_line(
        start,
        end,
        start_color,
        end_color,
        false
    );
    workbench_draw_sphere(end, sphere_radius, end_color, false);
}

void workbench_draw_armature_bone(const vec3s pos, const versors rot, const vec3s scale, const vec4s color)
{
    const matrix4f_t perspective_projection  = glms_perspective(
        radians(45), 
        global_engine->handle.app->window.aspect_ratio, 
        1.0f, 
        10000.0f
    );
    const assetmanager_t *const assetmanager = &global_engine->systems.assets;

    gpu_asset_t *const asset = assetmanager_get_gpu_loaded_asset_async(assetmanager, 0);
    if(!asset) {
        return;
    }
    ASSERT(asset->meshes.count);

    const rendercommand_t command = {
        .instance = (buffer_t){
            .raw_data = &(rendercommand_instance_primitive_mesh_t) {
                .translation = { pos.x, pos.y, pos.z, 0.f },
                .orientation = *(vec4s *)&rot, 
                .scale = glms_vec4(scale, 0.f),
                .color = color,
            },
            .size = sizeof(rendercommand_instance_primitive_mesh_t)
        },
        .vtx = {
            .type = RENDERCOMMAND_VTX_TYPE_MESH,
            .data.primitive = asset->meshes.data[GL_MESH_PRIMITIVES_TYPE_ARMATURE_BONE]->primitives[0],
        },
        .material = {
            .texture = {0},
            .shader = {
                .data = (glshader_t *)assetmanager_get_assetresource(assetmanager, ASSET_TYPE_GLSL_SHADER, global_workbench->primitives.mesh_shader_id),
                .uniforms = {
                    .count = 3,
                    .data = {
                       [0] = {
                           .name = str("projection"),
                           .value = perspective_projection
                       },
                       [1] = {
                           .name = str("view"),
                           .value = workbench__internal__get_camera_view()
                       },
                       [2] = {
                           .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_TEXTURE_AVAILABILITY],
                           .value.f32 = 0.f,
                       },
                       [3] = {
                           .name = ECS_UNIFORM_SUPPORTED_NAME_LOOKUP[ECS_UNIFORM_CAMERA_POSITION],
                           .value.vec3 = global_workbench->world_camera.handle->position,
                       }
                    }
                }
            }
        }
    };

    renderqueue_pass_command(&global_workbench->renderqueue, command);
}

void workbench_render_model_armature(const glmodel_t *model, const vec3s ws_pos, const versors ws_orientation)
{
    ASSERT(model->data->skins_count == 1);

    const assetmanager_t *const assetmanager = &global_engine->systems.assets;
    gpu_asset_t *const asset = assetmanager_get_gpu_loaded_asset_async(assetmanager, 0);
    if(!asset) {
        return;
    }
    const u32 total_joints  = model->data->skins[0].joints_count;
    cgltf_node **joints     = model->data->skins[0].joints;

    for(u32 joint_idx = 0; joint_idx < total_joints; joint_idx++)
    {
        const cgltf_node *child_node = joints[joint_idx];

        mat4s rot;
        vec4s translation;
        vec3s scale;
        mat4s ws_matrix = MATRIX4F_IDENTITY;

        ws_matrix = model->world_matrices[(u32)(child_node - model->data->nodes)];
        glms_decompose(ws_matrix, &translation, &rot, &scale);

        const vec3s curr_pos = glms_vec3(translation);
        f32 bone_length = 0.05f;

        if (child_node->children_count == 1)
        {
            const u32 c_idx = (u32)(child_node->children[0] - model->data->nodes);
            const vec3s child_pos = glms_vec3(model->world_matrices[c_idx].col[3]);
            bone_length = glms_vec3_distance(curr_pos, child_pos);
        }
        else if (child_node->children_count > 1)
        {
            f32 sum = 0.0f;
            for (u32 i = 0; i < child_node->children_count; i++)
            {
                const u32 c_idx = (u32)(child_node->children[i] - model->data->nodes);
                const vec3s child_pos = glms_vec3(model->world_matrices[c_idx].col[3]);
                sum += glms_vec3_distance(curr_pos, child_pos);
            }
            bone_length = (sum / (f32)child_node->children_count) * 0.5f;
        }
        else if (child_node->parent)
        {
            const u32 p_idx = (u32)(child_node->parent - model->data->nodes);
            const vec3s parent_pos = glms_vec3(model->world_matrices[p_idx].col[3]);
            bone_length = glms_vec3_distance(curr_pos, parent_pos) * 0.6f;
        }

        const f32 xz_scale = glm_max(bone_length * 0.85f, 0.08f);
        const vec3s bone_scale = { xz_scale, bone_length, xz_scale };

        workbench_draw_armature_bone(
            glms_vec3_add(ws_pos, glms_quat_rotatev(ws_orientation, glms_vec3(translation))), 
            glms_quat_mul(ws_orientation, glms_mat4_quat(rot)), 
            bone_scale,
            COLOR_CHARCOAL
        );
    }
}

joltshapecast_result_t joltphysics_sphere_shapecast_debug(const vec3f_t ray_pos, const vec3f_t dir, const f32 radius, const JPH_ObjectLayerFilter *objectlayer_filter)
{
    workbench_draw_raycast(ray_pos, COLOR_RED, glms_vec3_add(ray_pos, dir), COLOR_BLUE, radius);
    return joltphysics_sphere_shapecast(ray_pos, dir, radius, objectlayer_filter);
}


