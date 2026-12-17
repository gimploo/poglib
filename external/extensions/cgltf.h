#include "../cgltf/cgltf.h"
#include <poglib/basic.h>

/*=================================================================================================
  cgltf helpers ///////////////////////////////////////////////////////////////////////////////////
=================================================================================================*/

cgltf_accessor * cgltf_primitive_find_attribute(const cgltf_primitive *const primitive, const cgltf_attribute_type type, const u32 index)
{
    for (u8 idx = 0; idx < primitive->attributes_count; idx++)
        if (primitive->attributes[idx].type == type && primitive->attributes[idx].index == index) 
            return primitive->attributes[idx].data;

    return NULL;
}

/*=================================================================================================
  cgltf extensions ////////////////////////////////////////////////////////////////////////////////
=================================================================================================*/

typedef struct {

    bool has_properties;
    str_views_t views;

    struct {
        u32 iter_idx;
    } internal;


} cgltfext_node_custom_properties_t;


cgltfext_node_custom_properties_t   cgltfext_node_custom_properties(const cgltf_data *gltf_data, const cgltf_node *node);
str_pair_t                          cgltfext_get_next_custom_property_value_from_views(cgltfext_node_custom_properties_t *const self);
str_t                               cgltfext_get_custom_property_value_from_label(const cgltfext_node_custom_properties_t *self, const str_t label);

cgltfext_node_custom_properties_t cgltfext_node_custom_properties(const cgltf_data *gltf_data, const cgltf_node *node)
{
    const bool has_extras_configured = (node->mesh->extras.end_offset - node->mesh->extras.start_offset) != 0;
    if (!has_extras_configured) {
        return (cgltfext_node_custom_properties_t) {
            .has_properties = false,
        };
    }

    const str_t extras = str_from_cstr(gltf_data->json + node->mesh->extras.start_offset, node->mesh->extras.end_offset - node->mesh->extras.start_offset);
    const str_views_t views = str_split(
        str_rstrip(str_lstrip(extras,'{'), '}'), 
        ',', 
        runtime_scratcharena()
    );

    return (cgltfext_node_custom_properties_t) {
        .has_properties = true,
        .views = views,
    };
}


str_pair_t cgltfext_get_next_custom_property_value_from_views(
    cgltfext_node_custom_properties_t *const self
) {
    ASSERT(self->has_properties);
    const str_views_t views = self->views;

    if (views.count == (self->internal.iter_idx)) return (str_pair_t) { .pair = { STR_EMPTY, STR_EMPTY } };

    const str_pair_t pairs = str_partition(views.views[self->internal.iter_idx++], ':');
    return pairs;
}

str_t cgltfext_get_custom_property_value_from_label(
    const cgltfext_node_custom_properties_t *self,
    const str_t label
) {
    ASSERT(self->has_properties);
    const str_views_t views = self->views;

    for (u8 view_idx = 0; view_idx < views.count; view_idx++)
    {
        const str_pair_t pairs = str_partition(views.views[view_idx], ':');
        const str_t decoded_label = str_lrstrip(pairs.pair[0], '\"');

        if(str_cmp(decoded_label, label))
            return pairs.pair[1];
    }

    return STR_EMPTY;
}
