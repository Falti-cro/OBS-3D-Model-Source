#include <obs-module.h>
#include <obs.h>
#include <graphics/graphics.h>
#include <graphics/matrix4.h>
#include <util/bmem.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "obj-loader.hpp"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-3d-model-source", "en-US")

namespace {
struct ModelSource {
    obs_source_t *source = nullptr;
    std::string path;
    obj::Mesh mesh;
    std::string error;
    gs_effect_t *effect = nullptr;
    gs_vertbuffer_t *vertex_buffer = nullptr;
    gs_texrender_t *target = nullptr;
    uint32_t width = 1280;
    uint32_t height = 720;
    uint32_t vertex_count = 0;
    float position[3] = {0.0f, 0.0f, 0.0f};
    float rotation[3] = {0.0f, 0.0f, 0.0f};
    float scale[3] = {1.0f, 1.0f, 1.0f};
    bool render_attempt_logged = false;
    bool render_success_logged = false;
    bool render_blocked_logged = false;
    bool texrender_failure_logged = false;
    bool effect_no_pass_logged = false;
};

const char *source_name(void *) { return "3D Model Source (OBJ)"; }

void release_gpu(ModelSource *data)
{
    if (!data) return;
    if (data->vertex_buffer) {
        gs_vertexbuffer_destroy(data->vertex_buffer);
        data->vertex_buffer = nullptr;
    }
    if (data->target) {
        gs_texrender_destroy(data->target);
        data->target = nullptr;
    }
    if (data->effect) {
        gs_effect_destroy(data->effect);
        data->effect = nullptr;
    }
    data->vertex_count = 0;
}

bool upload_mesh(ModelSource *data)
{
    if (!data || data->mesh.vertices.empty()) {
        blog(LOG_WARNING, "[3D Model Source] GPU upload skipped: mesh is empty.");
        return false;
    }

    blog(LOG_INFO, "[3D Model Source] Uploading %zu triangle vertices to GPU.",
         data->mesh.vertices.size());
    gs_vb_data *vb = gs_vbdata_create();
    vb->num = data->mesh.vertices.size();
    vb->points = static_cast<vec3 *>(bzalloc(sizeof(vec3) * vb->num));
    vb->normals = static_cast<vec3 *>(bzalloc(sizeof(vec3) * vb->num));
    for (size_t i = 0; i < vb->num; ++i) {
        const auto &v = data->mesh.vertices[i];
        vec3_set(&vb->points[i], v.position[0], v.position[1], v.position[2]);
        vec3_set(&vb->normals[i], v.normal[0], v.normal[1], v.normal[2]);
    }
    data->vertex_buffer = gs_vertexbuffer_create(vb, GS_DUP_BUFFER);
    gs_vbdata_destroy(vb);
    data->vertex_count = static_cast<uint32_t>(data->mesh.vertices.size());
    if (!data->vertex_buffer) {
        blog(LOG_ERROR, "[3D Model Source] GPU vertex-buffer creation FAILED (%u vertices).",
             data->vertex_count);
        return false;
    }
    blog(LOG_INFO, "[3D Model Source] GPU vertex buffer created successfully (%u vertices).",
         data->vertex_count);
    return true;
}

void load_model(ModelSource *data)
{
    data->mesh = {};
    data->error.clear();
    data->vertex_count = 0;
    if (data->path.empty()) {
        blog(LOG_WARNING, "[3D Model Source] No OBJ path configured; nothing to load.");
        return;
    }

    blog(LOG_INFO, "[3D Model Source] Loading OBJ: '%s'", data->path.c_str());
    if (!obj::load(data->path, data->mesh, data->error)) {
        blog(LOG_ERROR, "[3D Model Source] OBJ LOAD FAILED: %s", data->error.c_str());
        return;
    }

    blog(LOG_INFO, "[3D Model Source] OBJ parsed successfully: %zu triangle vertices.",
         data->mesh.vertices.size());
    if (!upload_mesh(data))
        blog(LOG_ERROR, "[3D Model Source] OBJ parsed, but GPU upload failed.");
}

void *source_create(obs_data_t *settings, obs_source_t *source)
{
    auto *data = new ModelSource();
    data->source = source;
    const char *path = obs_data_get_string(settings, "obj_path");
    if (path) data->path = path;
    data->width = static_cast<uint32_t>(std::max<int64_t>(16, obs_data_get_int(settings, "width")));
    data->height = static_cast<uint32_t>(std::max<int64_t>(16, obs_data_get_int(settings, "height")));
    blog(LOG_INFO, "[3D Model Source] Creating source: OBJ='%s', output=%ux%u.",
         data->path.empty() ? "(not set)" : data->path.c_str(), data->width, data->height);
    for (int i = 0; i < 3; ++i) {
        const char *p = i == 0 ? "position_x" : i == 1 ? "position_y" : "position_z";
        const char *r = i == 0 ? "rotation_x" : i == 1 ? "rotation_y" : "rotation_z";
        const char *sc = i == 0 ? "scale_x" : i == 1 ? "scale_y" : "scale_z";
        data->position[i] = static_cast<float>(obs_data_get_double(settings, p));
        data->rotation[i] = static_cast<float>(obs_data_get_double(settings, r));
        const double value = obs_data_get_double(settings, sc);
        data->scale[i] = value == 0.0 ? 1.0f : static_cast<float>(value);
    }

    obs_enter_graphics();
    data->target = gs_texrender_create(GS_RGBA, GS_Z24_S8);
    blog(data->target ? LOG_INFO : LOG_ERROR,
         "[3D Model Source] Render target creation: %s.",
         data->target ? "OK" : "FAILED");

    char *effect_path = obs_module_file("effects/model.effect");
    char *error = nullptr;
    blog(LOG_INFO, "[3D Model Source] Loading effect: '%s'.",
         effect_path ? effect_path : "(path unavailable)");
    data->effect = effect_path ? gs_effect_create_from_file(effect_path, &error) : nullptr;
    bfree(effect_path);
    if (error) {
        blog(LOG_ERROR, "[3D Model Source] Effect compile error: %s", error);
        bfree(error);
    }
    if (!data->target || !data->effect) {
        blog(LOG_ERROR, "[3D Model Source] GPU renderer initialization FAILED (target=%s, effect=%s).",
             data->target ? "OK" : "NULL", data->effect ? "OK" : "NULL");
    } else {
        blog(LOG_INFO, "[3D Model Source] GPU renderer initialized successfully.");
        load_model(data);
    }
    obs_leave_graphics();
    return data;
}

void source_destroy(void *opaque)
{
    auto *data = static_cast<ModelSource *>(opaque);
    if (!data) return;
    obs_enter_graphics();
    release_gpu(data);
    blog(LOG_INFO, "[3D Model Source] Destroying source (OBJ='%s').", data->path.c_str());
    obs_leave_graphics();
    delete data;
}

void source_update(void *opaque, obs_data_t *settings)
{
    auto *data = static_cast<ModelSource *>(opaque);
    const char *path = obs_data_get_string(settings, "obj_path");
    const std::string new_path = path ? path : "";
    const bool path_changed = new_path != data->path;
    data->path = new_path;
    data->width = static_cast<uint32_t>(std::max<int64_t>(16, obs_data_get_int(settings, "width")));
    data->height = static_cast<uint32_t>(std::max<int64_t>(16, obs_data_get_int(settings, "height")));
    for (int i = 0; i < 3; ++i) {
        const char *p = i == 0 ? "position_x" : i == 1 ? "position_y" : "position_z";
        const char *r = i == 0 ? "rotation_x" : i == 1 ? "rotation_y" : "rotation_z";
        const char *sc = i == 0 ? "scale_x" : i == 1 ? "scale_y" : "scale_z";
        data->position[i] = static_cast<float>(obs_data_get_double(settings, p));
        data->rotation[i] = static_cast<float>(obs_data_get_double(settings, r));
        data->scale[i] = static_cast<float>(obs_data_get_double(settings, sc));
        if (std::abs(data->scale[i]) < 0.001f) data->scale[i] = 0.001f;
    }
    if (path_changed) {
        blog(LOG_INFO, "[3D Model Source] OBJ path changed to '%s'; reloading model.",
             data->path.empty() ? "(empty)" : data->path.c_str());
        obs_enter_graphics();
        if (data->vertex_buffer) {
            gs_vertexbuffer_destroy(data->vertex_buffer);
            data->vertex_buffer = nullptr;
        }
        data->vertex_count = 0;
        load_model(data);
        obs_leave_graphics();
    }
}

uint32_t source_width(void *opaque) { return static_cast<ModelSource *>(opaque)->width; }
uint32_t source_height(void *opaque) { return static_cast<ModelSource *>(opaque)->height; }

void source_render(void *opaque, gs_effect_t *)
{
    auto *data = static_cast<ModelSource *>(opaque);
    if (!data)
        return;

    if (!data->render_attempt_logged) {
        blog(LOG_INFO, "[3D Model Source] First render callback: target=%s, effect=%s, vertex_buffer=%s, vertices=%u.",
             data->target ? "OK" : "NULL",
             data->effect ? "OK" : "NULL",
             data->vertex_buffer ? "OK" : "NULL",
             data->vertex_count);
        data->render_attempt_logged = true;
    }

    if (!data->target || !data->effect || !data->vertex_buffer || !data->vertex_count) {
        if (!data->render_blocked_logged) {
            blog(LOG_ERROR, "[3D Model Source] Rendering blocked: target=%s, effect=%s, vertex_buffer=%s, vertices=%u. Check earlier load/initialization errors.",
                 data->target ? "OK" : "NULL",
                 data->effect ? "OK" : "NULL",
                 data->vertex_buffer ? "OK" : "NULL",
                 data->vertex_count);
            data->render_blocked_logged = true;
        }
        return;
    }

    // OBS 28 marks a texrender as rendered in gs_texrender_end().
    // Reset it before every frame; otherwise the next begin() returns false.
    gs_texrender_reset(data->target);
    if (!gs_texrender_begin(data->target, data->width, data->height)) {
        if (!data->texrender_failure_logged) {
            blog(LOG_ERROR, "[3D Model Source] gs_texrender_begin FAILED for %ux%u render target.",
                 data->width, data->height);
            data->texrender_failure_logged = true;
        }
        return;
    }

    vec4 clear;
    vec4_zero(&clear);
    gs_clear(GS_CLEAR_COLOR | GS_CLEAR_DEPTH, &clear, 1.0f, 0);
    gs_enable_depth_test(true);
    gs_depth_function(GS_LESS);
    gs_set_cull_mode(GS_NEITHER);
    gs_projection_push();
    // OBS 28.1.2 implements gs_perspective(), but gs_set_3d_mode() is a TODO stub.
    // Set the projection explicitly for the off-screen render target.
    const float aspect = static_cast<float>(data->width) /
                         static_cast<float>(data->height);
    gs_perspective(45.0f, aspect, 0.1f, 100.0f);

    gs_matrix_push();
    gs_matrix_identity();
    gs_matrix_translate3f(data->position[0], data->position[1], -4.0f + data->position[2]);
    constexpr float deg_to_rad = 0.017453292519943295f;
    gs_matrix_rotaa4f(1.0f, 0.0f, 0.0f, data->rotation[0] * deg_to_rad);
    gs_matrix_rotaa4f(0.0f, 1.0f, 0.0f, data->rotation[1] * deg_to_rad);
    gs_matrix_rotaa4f(0.0f, 0.0f, 1.0f, data->rotation[2] * deg_to_rad);
    gs_matrix_scale3f(data->scale[0], data->scale[1], data->scale[2]);

    matrix4 world;
    gs_matrix_get(&world);
    gs_effect_set_matrix4(gs_effect_get_world_matrix(data->effect), &world);

    // In OBS, ViewProj is generated from the current graphics matrix stack.
    // Keep that stack at identity while drawing because World is supplied
    // separately above; otherwise the model transform is applied twice.
    gs_matrix_identity();

    vec3 light;
    vec3_set(&light, -0.35f, 0.65f, -1.0f);
    vec3_norm(&light, &light);
    gs_effect_set_vec3(gs_effect_get_param_by_name(data->effect, "LightDirection"), &light);
    vec3 color;
    vec3_set(&color, 0.78f, 0.84f, 0.95f);
    gs_effect_set_vec3(gs_effect_get_param_by_name(data->effect, "BaseColor"), &color);

    gs_load_vertexbuffer(data->vertex_buffer);
    bool drew_geometry = false;
    while (gs_effect_loop(data->effect, "Draw")) {
        gs_draw(GS_TRIS, 0, data->vertex_count);
        drew_geometry = true;
    }
    if (!drew_geometry && !data->effect_no_pass_logged) {
        blog(LOG_ERROR, "[3D Model Source] Effect technique 'Draw' produced no rendering pass. Check shader technique/pass and OBS graphics state.");
        data->effect_no_pass_logged = true;
    }

    gs_matrix_pop();
    gs_projection_pop();
    gs_enable_depth_test(false);
    gs_set_cull_mode(GS_BACK);
    gs_texrender_end(data->target);

    gs_texture_t *texture = gs_texrender_get_texture(data->target);
    if (!texture) {
        if (!data->render_blocked_logged) {
            blog(LOG_ERROR, "[3D Model Source] Render finished, but gs_texrender_get_texture returned NULL.");
            data->render_blocked_logged = true;
        }
        return;
    }

    // OBS_SOURCE_CUSTOM_DRAW disables OBS' automatic default-effect wrapper.
    // Therefore obs_source_draw() is invalid here ("no active effect").
    // Draw the render-target texture explicitly with OBS' shared default effect.
    gs_effect_t *output_effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
    if (!output_effect) {
        if (!data->render_blocked_logged) {
            blog(LOG_ERROR, "[3D Model Source] OUTPUT FAILED: obs_get_base_effect(OBS_EFFECT_DEFAULT) returned NULL.");
            data->render_blocked_logged = true;
        }
        return;
    }

    gs_eparam_t *image_param = gs_effect_get_param_by_name(output_effect, "image");
    if (!image_param) {
        if (!data->render_blocked_logged) {
            blog(LOG_ERROR, "[3D Model Source] OUTPUT FAILED: default OBS effect has no 'image' parameter.");
            data->render_blocked_logged = true;
        }
        return;
    }

    gs_effect_set_texture(image_param, texture);
    bool output_pass_executed = false;
    while (gs_effect_loop(output_effect, "Draw")) {
        gs_draw_sprite(texture, 0, data->width, data->height);
        output_pass_executed = true;
    }

    if (!output_pass_executed) {
        if (!data->render_blocked_logged) {
            blog(LOG_ERROR, "[3D Model Source] OUTPUT FAILED: OBS default effect technique 'Draw' executed no pass.");
            data->render_blocked_logged = true;
        }
        return;
    }

    if (!data->render_success_logged) {
        blog(LOG_INFO, "[3D Model Source] OUTPUT OK: render-target texture drawn with OBS default effect (%ux%u, %u vertices).",
             data->width, data->height, data->vertex_count);
        data->render_success_logged = true;
    }
}

obs_properties_t *source_properties(void *)
{
    obs_properties_t *props = obs_properties_create();
    obs_properties_add_path(props, "obj_path", "OBJ file", OBS_PATH_FILE,
                            "Wavefront OBJ (*.obj);;All files (*.*)", nullptr);
    obs_properties_add_int(props, "width", "Output width", 16, 8192, 16);
    obs_properties_add_int(props, "height", "Output height", 16, 8192, 16);
    const char *axes[] = {"X", "Y", "Z"};
    const char *pos[] = {"position_x", "position_y", "position_z"};
    const char *rot[] = {"rotation_x", "rotation_y", "rotation_z"};
    const char *scale[] = {"scale_x", "scale_y", "scale_z"};
    for (int i = 0; i < 3; ++i) {
        const std::string p = std::string("Position ") + axes[i];
        const std::string r = std::string("Rotation ") + axes[i] + " (degrees)";
        const std::string s = std::string("Scale ") + axes[i];
        obs_properties_add_float(props, pos[i], p.c_str(), -100.0, 100.0, 0.01);
        obs_properties_add_float(props, rot[i], r.c_str(), -36000.0, 36000.0, 1.0);
        obs_properties_add_float(props, scale[i], s.c_str(), 0.001, 1000.0, 0.01);
    }
    return props;
}

void source_defaults(obs_data_t *settings)
{
    obs_data_set_default_int(settings, "width", 1280);
    obs_data_set_default_int(settings, "height", 720);
    obs_data_set_default_double(settings, "scale_x", 1.0);
    obs_data_set_default_double(settings, "scale_y", 1.0);
    obs_data_set_default_double(settings, "scale_z", 1.0);
}
}

bool obs_module_load(void)
{
    blog(LOG_INFO, "[3D Model Source] Plugin build version: %s", PLUGIN_BUILD_VERSION);
    static obs_source_info info = {};
    info.id = "obs_3d_model_source";
    info.type = OBS_SOURCE_TYPE_INPUT;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = source_name;
    info.create = source_create;
    info.destroy = source_destroy;
    info.update = source_update;
    info.get_width = source_width;
    info.get_height = source_height;
    info.get_defaults = source_defaults;
    info.get_properties = source_properties;
    info.video_render = source_render;
    obs_register_source(&info);
    blog(LOG_INFO, "[obs-3d-model-source] registered real-time OBJ 3D source");
    return true;
}
