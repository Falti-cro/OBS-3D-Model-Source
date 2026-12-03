#include <obs-module.h>
#include <obs.h>

#include <memory>
#include <string>

#include "obj-loader.hpp"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-3d-model-source", "en-US")

namespace {
struct ModelSource {
    std::string path;
    obj::Mesh mesh;
    std::string error;
    int width = 1920;
    int height = 1080;
    float position[3] = {0.0f, 0.0f, 0.0f};
    float rotation[3] = {0.0f, 0.0f, 0.0f};
    float scale[3] = {1.0f, 1.0f, 1.0f};
};

const char *source_name(void *) { return "3D Model Source"; }

void *source_create(obs_data_t *settings, obs_source_t *)
{
    auto *data = new ModelSource();
    obs_data_t *s = settings;
    const char *path = obs_data_get_string(s, "obj_path");
    if (path) data->path = path;
    data->width = static_cast<int>(obs_data_get_int(s, "width"));
    data->height = static_cast<int>(obs_data_get_int(s, "height"));
    if (data->width < 1) data->width = 1920;
    if (data->height < 1) data->height = 1080;
    for (int i = 0; i < 3; ++i) {
        const char *p = i == 0 ? "position_x" : i == 1 ? "position_y" : "position_z";
        const char *r = i == 0 ? "rotation_x" : i == 1 ? "rotation_y" : "rotation_z";
        const char *sc = i == 0 ? "scale_x" : i == 1 ? "scale_y" : "scale_z";
        data->position[i] = static_cast<float>(obs_data_get_double(s, p));
        data->rotation[i] = static_cast<float>(obs_data_get_double(s, r));
        const double value = obs_data_get_double(s, sc);
        data->scale[i] = value == 0.0 ? 1.0f : static_cast<float>(value);
    }
    if (!data->path.empty())
        obj::load(data->path, data->mesh, data->error);
    return data;
}

void source_destroy(void *opaque) { delete static_cast<ModelSource *>(opaque); }

void source_update(void *opaque, obs_data_t *settings)
{
    auto *data = static_cast<ModelSource *>(opaque);
    const char *path = obs_data_get_string(settings, "obj_path");
    data->path = path ? path : "";
    data->width = static_cast<int>(obs_data_get_int(settings, "width"));
    data->height = static_cast<int>(obs_data_get_int(settings, "height"));
    for (int i = 0; i < 3; ++i) {
        const char *p = i == 0 ? "position_x" : i == 1 ? "position_y" : "position_z";
        const char *r = i == 0 ? "rotation_x" : i == 1 ? "rotation_y" : "rotation_z";
        const char *sc = i == 0 ? "scale_x" : i == 1 ? "scale_y" : "scale_z";
        data->position[i] = static_cast<float>(obs_data_get_double(settings, p));
        data->rotation[i] = static_cast<float>(obs_data_get_double(settings, r));
        data->scale[i] = static_cast<float>(obs_data_get_double(settings, sc));
        if (data->scale[i] == 0.0f) data->scale[i] = 1.0f;
    }
    data->mesh = {};
    data->error.clear();
    if (!data->path.empty())
        obj::load(data->path, data->mesh, data->error);
}

uint32_t source_width(void *opaque) { return static_cast<ModelSource *>(opaque)->width; }
uint32_t source_height(void *opaque) { return static_cast<ModelSource *>(opaque)->height; }

obs_properties_t *source_properties(void *)
{
    obs_properties_t *props = obs_properties_create();
    obs_properties_add_path(props, "obj_path", "OBJ file", OBS_PATH_FILE, "Wavefront OBJ (*.obj);;All files (*.*)", nullptr);
    obs_properties_add_int(props, "width", "Canvas width", 16, 8192, 16);
    obs_properties_add_int(props, "height", "Canvas height", 16, 8192, 16);
    const char *axes[] = {"X", "Y", "Z"};
    const char *pos[] = {"position_x", "position_y", "position_z"};
    const char *rot[] = {"rotation_x", "rotation_y", "rotation_z"};
    const char *scale[] = {"scale_x", "scale_y", "scale_z"};
    for (int i = 0; i < 3; ++i) {
        obs_properties_add_float(props, pos[i], (std::string("Position ") + axes[i]).c_str(), -10000.0, 10000.0, 0.1);
        obs_properties_add_float(props, rot[i], (std::string("Rotation ") + axes[i]).c_str(), -36000.0, 36000.0, 1.0);
        obs_properties_add_float(props, scale[i], (std::string("Scale ") + axes[i]).c_str(), 0.001, 10000.0, 0.01);
    }
    return props;
}

void source_defaults(obs_data_t *settings)
{
    obs_data_set_default_int(settings, "width", 1920);
    obs_data_set_default_int(settings, "height", 1080);
    obs_data_set_default_double(settings, "scale_x", 1.0);
    obs_data_set_default_double(settings, "scale_y", 1.0);
    obs_data_set_default_double(settings, "scale_z", 1.0);
}
}

bool obs_module_load(void)
{
    static obs_source_info info = {};
    info.id = "obs_3d_model_source";
    info.type = OBS_SOURCE_TYPE_INPUT;
    info.output_flags = OBS_SOURCE_VIDEO;
    info.get_name = source_name;
    info.create = source_create;
    info.destroy = source_destroy;
    info.update = source_update;
    info.get_width = source_width;
    info.get_height = source_height;
    info.get_defaults = source_defaults;
    info.get_properties = source_properties;
    // The renderer is intentionally not registered until the GPU mesh/effect
    // implementation is complete. This first milestone validates source UI and OBJ parsing.
    info.video_render = nullptr;
    obs_register_source(&info);
    blog(LOG_INFO, "[obs-3d-model-source] registered development source (OBJ parser milestone)");
    return true;
}
