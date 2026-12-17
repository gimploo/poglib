#pragma once
#include <poglib/gfx/glrenderer3d.h>
#include "poglib/basic/common.h"
#include "poglib/basic/dbg.h"
#include "poglib/basic/ds/list.h"
#include "poglib/basic/stack_arena.h"
#include "poglib/gfx/gl/instance-buffer.h"
#include "poglib/gfx/gl/shader.h"
#include "poglib/gfx/gl/types.h"
#include "poglib/pipeline/render/common.h"
#include "poglib/pipeline/render/render_command.h"

renderqueue_t       renderqueue_init(void);
void                renderqueue_pass_command(renderqueue_t *const self, const rendercommand_t command);
void                renderqueue_dispatch(renderqueue_t * const self);
void                renderqueue_flush(renderqueue_t * const self);
void                renderqueue_destroy(renderqueue_t * const self);

#ifndef IGNORE_RENDER_QUEUE_IMPLEMENTATION

INTERNAL void renderqueue__internal_validate_command(renderqueue_t *const, const rendercommand_t);
INTERNAL bool renderqueue__internal__check_for_batchable_commands(renderqueue_t * const queue, const rendercommand_t command);
INTERNAL void renderqueue__internal_add_to_bucket(list_t * const render_commands, const rendercommand_t command);
INTERNAL void rendercommand__internal_shader_upload_uniforms(const rendercommand_t * const command);
INTERNAL void renderqueue__internal__draw_lines(const list_t *const commands);
INTERNAL void renderqueue__internal__draw_triangles(const list_t *const commands);

renderqueue_t renderqueue_init(void)
{
    return (renderqueue_t ){
        .buckets = {0},
        .internal   = {
            .instancebuffer     = glinstancebuffer_init(2 * MB),
            .frame_arena        = arena_init(NULL),
        },
    };
}

INTERNAL void renderqueue__internal_bucket_init_and_add_command(renderqueue_t *const self, const rendercommand_t command)
{
    list_t new_bucket = list_init(rendercommand_t, self->internal.frame_arena);
    list_append(&new_bucket, command);
    list_append(&self->buckets, new_bucket);
}

INTERNAL rendercommand_t renderqueue__internal__configure_instance_buffer(renderqueue_t *const self, const rendercommand_t cmd)
{
    ASSERT(cmd.instance.raw_data && cmd.instance.size);
    rendercommand_t result = cmd;
    result.instance.raw_data = arena_store(self->internal.frame_arena, cmd.instance.raw_data, cmd.instance.size);
    return result;
}

void renderqueue_pass_command(renderqueue_t *const self, const rendercommand_t cmd)
{
    ASSERT(self);
    renderqueue__internal_validate_command(self, cmd);

    const rendercommand_t command = cmd.instance.size 
        ? renderqueue__internal__configure_instance_buffer(self, cmd) 
        : cmd;

    if (!list_is_init(&self->buckets)) {

        self->buckets = list_init(list_t, self->internal.frame_arena);
        renderqueue__internal_bucket_init_and_add_command(self, command);

    } else if (!renderqueue__internal__check_for_batchable_commands(self, command)) {

        renderqueue__internal_bucket_init_and_add_command(self, command);

    }
}

void renderqueue_destroy(renderqueue_t *const self)
{
    ASSERT(self);
    glinstancebuffer_destroy(&self->internal.instancebuffer);
    arena_destroy(self->internal.frame_arena);
}

void renderqueue__internal_validate_command(renderqueue_t *const queue, const rendercommand_t command)
{
    //TODO: validation for textures also (solution - sort the command texture ids in desc order before compare to avoid
    //unintentional mismatches - or through an error during runtime to reorder the textures (better) so we can avoid the sorting
    //all together

    if (command.vtx.type == RENDERCOMMAND_VTX_TYPE_MESH)
    {
        //NOTE: Mesh validation
        ASSERT(command.vtx.data.primitive);
        ASSERT(command.vtx.data.primitive->vao_id > 0);
        ASSERT(command.vtx.data.primitive->attribute_count > 0);
        ASSERT(command.vtx.data.primitive->index_count > 0);
    }

    if (command.vtx.type == RENDERCOMMAND_VTX_TYPE_TRIANGLES || command.vtx.type == RENDERCOMMAND_VTX_TYPE_LINE) 
    {
        ASSERT(command.material.texture.count == 0);
        ASSERT(command.instance.size == 0);
    }

    {
        //NOTE: Shader + uniform validation
        ASSERT(command.material.shader.data);
        if (command.material.shader.data && (command.material.shader.uniforms.count != glshader_get_uniform_count(command.material.shader.data)))
            eprint("Render command is missing uniform value, check shader `%.*s` or `%.*s` to find missing uniforms - (shader expects %u uniforms but provided %u uniforms", 
                command.material.shader.data->vs.len, command.material.shader.data->vs.data, 
                command.material.shader.data->fg.len, command.material.shader.data->fg.data,
                glshader_get_uniform_count(command.material.shader.data),
                command.material.shader.uniforms.count
            );
    }

    {
        //NOTE: instance data is passed as stack pointer references - will use the arena to allocate to better simplify the API.
        //Also this would reduce the memory layout for entire renderqueue since we eariler was sticking to 512 size buffer for each command
        if (command.instance.raw_data && !command.instance.size) eprint("Found instance data but size not specified");
        if (!command.instance.raw_data && command.instance.size) eprint("Instance size initalized but instance data is null");

    }
}

void renderqueue__internal_add_to_bucket(list_t * const bucket, const rendercommand_t command)
{
    list_append(bucket, command);
}

INTERNAL bool renderqueue__internal__check_for_batchable_commands(renderqueue_t *const self, const rendercommand_t command)
{
    list_iterator(&self->buckets, iter)
    {
        list_t *const bucket = iter;

        const rendercommand_t *const first_render_command = bucket->len
            ? list_get_value(bucket, 0)
            : NULL;

        //NOTE: is the buckets empty and no commands found add to it
        if (!first_render_command) {
            renderqueue__internal_add_to_bucket(bucket, command);
            return true;
        };

        if (command.vtx.type == first_render_command->vtx.type) 
        {
            if (command.vtx.type == RENDERCOMMAND_VTX_TYPE_MESH) {

                if (command.vtx.data.primitive->vao_id != first_render_command->vtx.data.primitive->vao_id)   continue;
                if (command.enable_wireframe != first_render_command->enable_wireframe)             continue;

            } else if (command.vtx.type == RENDERCOMMAND_VTX_TYPE_TRIANGLES) {

                if (command.enable_wireframe != first_render_command->enable_wireframe) continue;

            }
        }

        const bool has_same_shader = rendercommand__internal_compare_shader_and_uniforms(
            first_render_command, 
            &command
        );
        if (!has_same_shader) continue;

        const bool has_same_texture = rendercommand__internal_compare_textures_ids(
            first_render_command, 
            &command
        );
        if (!has_same_texture) continue;

        const bool has_same_instance_size = first_render_command->instance.size == command.instance.size;
        if (!has_same_instance_size) 
            continue;

        renderqueue__internal_add_to_bucket(bucket, command);
        return true;
    }
    return false;
}

i32 renderqueue__internal_qsort_compare(const void *x, const void *y)
{
    //NOTE: havent taken cull option into account, do we need it here ?

    const list_t *bucket_a = (const list_t *)x;
    const list_t *bucket_b = (const list_t *)y;

    bool has_a = bucket_a->len > 0;
    bool has_b = bucket_b->len > 0;

    if (!has_a && !has_b) return 0;
    if (!has_a) return 1;
    if (!has_b) return -1;

    const rendercommand_t *cmd_a = (rendercommand_t *)list_get_value(bucket_a, 0);
    const rendercommand_t *cmd_b = (rendercommand_t *)list_get_value(bucket_b, 0);

    const u32 shaderid_a = (cmd_a->material.shader.data == NULL) 
        ? 0
        : cmd_a->material.shader.data->id;

    const u32 shaderid_b = (cmd_b->material.shader.data == NULL) 
        ? 0
        : cmd_b->material.shader.data->id;

    if (shaderid_a < shaderid_b) return 1;
    if (shaderid_a > shaderid_b) return -1;
    return 0;
}

void renderqueue__internal_render_all_meshes_in_bucket(const list_t * const bucket, const gluniforms_t add_uniforms)
{
    list_iterator(bucket, iter)
    {
        const rendercommand_t *const command = iter;
        const glshader_t * const shader = command->material.shader.data;
        ASSERT(shader);

        GL_CHECK(glBindVertexArray(command->vtx.data.primitive->vao_id));

        glshader_upload_uniforms(shader, command->material.shader.uniforms);

        for (u16 addi_uniform_idx = 0; addi_uniform_idx < add_uniforms.count; addi_uniform_idx++)
        {
            glshader_upload_uniform(shader, add_uniforms.data[addi_uniform_idx].name, add_uniforms.data[addi_uniform_idx].value);
        }

        GL_CHECK(glDrawElements(
            GL_TRIANGLES, 
            command->vtx.data.primitive->index_count, 
            command->vtx.data.primitive->index_type, 
            0
        ));
    }
}

INTERNAL void renderqueue__internal__dispatch(renderqueue_t *const self, const bool is_depth_pass, const gluniforms_t add_uniforms);

void renderqueue_dispatch(renderqueue_t *const self)
{
    renderqueue__internal__dispatch(self, false, (gluniforms_t){0});
}

void renderqueue_dispatch_depthpass(renderqueue_t *const self, const bool is_depth_pass, const gluniforms_t add_uniforms)
{
    renderqueue__internal__dispatch(self, is_depth_pass, add_uniforms);
}

INTERNAL void renderqueue__internal__dispatch(renderqueue_t *const self, const bool is_depth_pass, const gluniforms_t add_uniforms)
{
    qsort(self->buckets.data, self->buckets.len, sizeof(list_t), renderqueue__internal_qsort_compare);

    u32 binded_shader_id = 0;
    u32 instance_starting_offset = 0;

    glinstancebuffer_begin_write(&self->internal.instancebuffer);

    list_iterator(&self->buckets, iter)
    {
        const list_t *bucket_commands = iter;
        if (!bucket_commands->len) continue;

        const rendercommand_t *const first_command = list_get_value(bucket_commands, 0);

        if (is_depth_pass && !first_command->include_in_depth_pass) continue;
        if (first_command->vtx.type == RENDERCOMMAND_VTX_TYPE_LINE) continue;
        if (first_command->vtx.type == RENDERCOMMAND_VTX_TYPE_TRIANGLES) continue;
        if (first_command->instance.size <= 0) continue;

        list_iterator(bucket_commands, iter)
        {
            const rendercommand_t *const cmd = (rendercommand_t *)iter;
            glinstancebuffer_push(&self->internal.instancebuffer, cmd->instance.raw_data, cmd->instance.size);
        }
    }
    glinstancebuffer_upload(&self->internal.instancebuffer);

#if MODERN_OPENGL_SUPPORTED_PLATFORM
    GL_CHECK(glMemoryBarrier(GL_CLIENT_MAPPED_BUFFER_BARRIER_BIT));
#endif

    list_iterator(&self->buckets, iter)
    {
        const list_t *bucket = iter;
        if (!bucket->len) continue;

        const rendercommand_t *const first_command = list_get_value(bucket, 0);
        if (is_depth_pass && !first_command->include_in_depth_pass) continue;

        if (is_depth_pass) {

            GL_CHECK(glDisable(GL_FRAMEBUFFER_SRGB));
            GL_CHECK(glEnable(GL_CULL_FACE));
            GL_CHECK(glCullFace(GL_FRONT));

        } else {

            GL_CHECK(glEnable(GL_FRAMEBUFFER_SRGB));

            if (first_command->disable_backface_culling) {

                GL_CHECK(glDisable(GL_CULL_FACE));

            } else {

                GL_CHECK(glEnable(GL_CULL_FACE));
                GL_CHECK(glCullFace(GL_BACK));

            }

            if (first_command->disable_color_attachment_1) {
                GL_CHECK(glColorMaski(1, false, false, false, false));
            } else {
                GL_CHECK(glColorMaski(1, true, true, true, true));
            }
        }

        if (first_command->vtx.type == RENDERCOMMAND_VTX_TYPE_LINE && !is_depth_pass) {
            renderqueue__internal__draw_lines(bucket);
            continue;
        }

        if (first_command->vtx.type == RENDERCOMMAND_VTX_TYPE_TRIANGLES && !is_depth_pass) {
            renderqueue__internal__draw_triangles(bucket);
            continue;
        }

        ASSERT(first_command->vtx.data.primitive->vao_id);

        if (first_command->enable_wireframe)    GL_CHECK(glPolygonMode(GL_FRONT_AND_BACK, GL_LINE));
        else                                    GL_CHECK(glPolygonMode(GL_FRONT_AND_BACK, GL_FILL));

        //NOTE: bind shader
        const glshader_t *const shader = first_command->material.shader.data;
        if (binded_shader_id != shader->id) {
            GL_CHECK(glUseProgram(shader->id));
            binded_shader_id = shader->id;
        }

        //NOTE: bind textures
        const u8 total_textures = first_command->material.texture.count;
        struct {
            bool is_array;
            u8 tex_idx;
        } texture_binding_ids[ARRAY_LEN(first_command->material.texture.items)] = {0};
        if (!is_depth_pass) {
            for(u8 tex_idx = 0; (tex_idx < total_textures); tex_idx++) 
            {
                const gltextureitem_t *item = &first_command->material.texture.items[tex_idx];
                switch (item->type) {
                    case GL_TEXTURE_TYPE_CUBEMAP:
                        GL_CHECK(glDisable(GL_CULL_FACE));
                        GL_CHECK(glDepthMask(false));
                        GL_CHECK(glDepthFunc(GL_LEQUAL));
                        GL_CHECK(glBindTexture(GL_TEXTURE_CUBE_MAP, item->tex_id));
                    break;
                    case GL_TEXTURE_TYPE_ARRAY:
                        texture_binding_ids[tex_idx].tex_idx = item->binding_id;
                        texture_binding_ids[tex_idx].is_array = true;
                        GL_CHECK(glActiveTexture(GL_TEXTURE0 + item->binding_id));
                        GL_CHECK(glBindTexture(GL_TEXTURE_2D_ARRAY, item->tex_id));
                    break;
                    default:
                        texture_binding_ids[tex_idx].tex_idx = item->binding_id;
                        GL_CHECK(glActiveTexture(GL_TEXTURE0 + item->binding_id));
                        GL_CHECK(glBindTexture(GL_TEXTURE_2D, item->tex_id));
                    break;
                }
            }
        }

        //NOTE: Use instance if configured
        const bool is_instanced = first_command->instance.size > 0;
        if (is_instanced) {
            //NOTE: instance data was already staged and uploaded in the pre-pass above
            GL_CHECK(glBindVertexArray(first_command->vtx.data.primitive->vao_id));

            glinstancebuffer_bind(
                &self->internal.instancebuffer,
                instance_starting_offset,
                bucket->len * first_command->instance.size
            );
            instance_starting_offset += bucket->len * first_command->instance.size;

            if (binded_shader_id) {

                glshader_upload_uniforms(shader, first_command->material.shader.uniforms);

                for (u16 addi_uniform_idx = 0; addi_uniform_idx < add_uniforms.count; addi_uniform_idx++)
                {
                    glshader_upload_uniform(shader, add_uniforms.data[addi_uniform_idx].name, add_uniforms.data[addi_uniform_idx].value);
                }
            }

            GL_CHECK(glDrawElementsInstanced(
                GL_TRIANGLES, 
                first_command->vtx.data.primitive->index_count, 
                first_command->vtx.data.primitive->index_type, 
                0,
                bucket->len));

        } else {

            renderqueue__internal_render_all_meshes_in_bucket(bucket, add_uniforms);

        }

        if (!is_depth_pass) {
            for(u8 texture_idx = 0; texture_idx < total_textures; texture_idx++)
            {
                GL_CHECK(glActiveTexture(GL_TEXTURE0 + texture_binding_ids[texture_idx].tex_idx));
                if (texture_binding_ids[texture_idx].is_array) 
                    GL_CHECK(glBindTexture(GL_TEXTURE_2D_ARRAY, 0));
                else GL_CHECK(glBindTexture(GL_TEXTURE_2D, 0));
            }
        }
        GL_CHECK(glBindVertexArray(0));
    }
    glinstancebuffer_unbind(&self->internal.instancebuffer);
}

void renderqueue_flush(renderqueue_t *const self)
{
    memset(&self->buckets, 0, sizeof(self->buckets));
    arena_clear(self->internal.frame_arena);
}

INTERNAL void renderqueue__internal__draw_lines(const list_t *const commands)
{
    const u32 buffersize = commands->len * sizeof(f32) * 14;
    buffer_t buffer = {
        .raw_data = stackarena_push(global_runtimectx->stackarena, buffersize),
        .size = 0 
    };

    list_iterator(commands, iter)
    {
        ASSERT(buffer.size <= buffersize);
        const rendercommand_t *const command = iter;
        const f32 vtx_buffer[] = {
            command->vtx.data.line.start.x,  command->vtx.data.line.start.y,  command->vtx.data.line.start.z,  command->vtx.data.line.startcolor.r, command->vtx.data.line.startcolor.g, command->vtx.data.line.startcolor.b, command->vtx.data.line.startcolor.a,
            command->vtx.data.line.end.x,    command->vtx.data.line.end.y,    command->vtx.data.line.end.z,    command->vtx.data.line.endcolor.r, command->vtx.data.line.endcolor.g, command->vtx.data.line.endcolor.b, command->vtx.data.line.endcolor.a,
        };
        memcpy((u8 *)buffer.raw_data + buffer.size, vtx_buffer, sizeof(vtx_buffer));
        buffer.size += sizeof(vtx_buffer);
    }

    const glshader_t *const shader  = ((rendercommand_t *)commands->data)->material.shader.data;
    const gluniforms_t uniforms     = ((rendercommand_t *)commands->data)->material.shader.uniforms;
    ASSERT(shader);
    ASSERT(uniforms.count);

    glrenderer3d_drawcall((glrendercall_t){
        .draw_mode = GL_LINES,
        .vtx = {
            [VBO_STREAM_TYPE_GEOMETRY] = buffer,
        },
        .shader_config = {
            .shader = shader,
            .uniforms = uniforms,
        },
        .attrs = {
            .count = 2,
            .attr = {
                [0] = { 
                    .ncmp = 3, 
                    .interleaved = {
                        .offset = 0,
                        .stride = sizeof(f32) * 7
                    }, 
                    .type = GL_FLOAT 
                },
                [1] = { 
                    .ncmp = 4, 
                    .interleaved = {
                        .offset = sizeof(f32) * 3,
                        .stride = sizeof(f32) * 7
                    }, 
                    .type = GL_FLOAT 
                }
            }
        }
    });

    stackarena_pop(global_runtimectx->stackarena);
}

INTERNAL void renderqueue__internal__draw_triangles(const list_t *const commands)
{
    const u32 buffersize = commands->len * (sizeof(vec3s[3]) + sizeof(vec4s[3]));
    buffer_t buffer = {
        .raw_data = stackarena_push(global_runtimectx->stackarena, buffersize),
        .size = 0 
    };

    list_iterator(commands, iter)
    {
        ASSERT(buffer.size <= buffersize);
        const rendercommand_t *const command = iter;
        const f32 vtx_buffer[] = {
            command->vtx.data.triangle.points[0].x,  command->vtx.data.triangle.points[0].y,  command->vtx.data.triangle.points[0].z,  command->vtx.data.triangle.color.r, command->vtx.data.triangle.color.g, command->vtx.data.triangle.color.b, command->vtx.data.triangle.color.a,
            command->vtx.data.triangle.points[1].x,  command->vtx.data.triangle.points[1].y,  command->vtx.data.triangle.points[1].z,  command->vtx.data.triangle.color.r, command->vtx.data.triangle.color.g, command->vtx.data.triangle.color.b, command->vtx.data.triangle.color.a,
            command->vtx.data.triangle.points[2].x,  command->vtx.data.triangle.points[2].y,  command->vtx.data.triangle.points[2].z,  command->vtx.data.triangle.color.r, command->vtx.data.triangle.color.g, command->vtx.data.triangle.color.b, command->vtx.data.triangle.color.a,
        };
        memcpy((u8 *)buffer.raw_data + buffer.size, vtx_buffer, sizeof(vtx_buffer));
        buffer.size += sizeof(vtx_buffer);
    }

    const glshader_t *const shader  = ((rendercommand_t *)commands->data)->material.shader.data;        ASSERT(shader);
    const gluniforms_t uniforms     = ((rendercommand_t *)commands->data)->material.shader.uniforms;    ASSERT(uniforms.count);
    const bool is_wireframe         = ((rendercommand_t *)commands->data)->enable_wireframe;

    glrenderer3d_drawcall((glrendercall_t){
        .draw_mode = GL_TRIANGLES,
        .is_wireframe = is_wireframe,
        .vtx = {
            [VBO_STREAM_TYPE_GEOMETRY] = buffer,
        },
        .shader_config = {
            .shader = shader,
            .uniforms = uniforms,
        },
        .attrs = {
            .count = 2,
            .attr = {
                [0] = { 
                    .ncmp = 3, 
                    .interleaved = {
                        .offset = 0,
                        .stride = sizeof(f32) * 7
                    }, 
                    .type = GL_FLOAT 
                },
                [1] = { 
                    .ncmp = 4, 
                    .interleaved = {
                        .offset = sizeof(f32) * 3,
                        .stride = sizeof(f32) * 7
                    }, 
                    .type = GL_FLOAT 
                }
            }
        }
    });

    stackarena_pop(global_runtimectx->stackarena);
}

#endif
