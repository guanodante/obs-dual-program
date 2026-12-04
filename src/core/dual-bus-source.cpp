#include "dual-bus-source.h"
#include "dual-program-manager.h"
#include "program-bus.h"

#include <graphics/graphics.h>
#include <atomic>

namespace DualProgram {

namespace {

DualProgramManager *g_manager = nullptr;

struct DualBusSourceData {
    obs_source_t *self = nullptr;
    int busIndex = 1; // 0 = Program 1, 1 = Program 2 (default CCTV)
    gs_texrender_t *texrender = nullptr;
    std::atomic<bool> rendering{false};
};

const char *dual_bus_source_get_name(void *)
{
    return "Dual Program Bus (Stream / CCTV)";
}

void dual_bus_source_update(void *data, obs_data_t *settings)
{
    auto *ctx = static_cast<DualBusSourceData *>(data);
    ctx->busIndex = static_cast<int>(obs_data_get_int(settings, "bus_index"));
}

void *dual_bus_source_create(obs_data_t *settings, obs_source_t *source)
{
    auto *ctx = new DualBusSourceData();
    ctx->self = source;
    dual_bus_source_update(ctx, settings);
    return ctx;
}

void dual_bus_source_destroy(void *data)
{
    auto *ctx = static_cast<DualBusSourceData *>(data);
    if (ctx->texrender) {
        obs_enter_graphics();
        gs_texrender_destroy(ctx->texrender);
        obs_leave_graphics();
        ctx->texrender = nullptr;
    }
    delete ctx;
}

obs_properties_t *dual_bus_source_properties(void *)
{
    obs_properties_t *props = obs_properties_create();
    obs_property_t *list = obs_properties_add_list(
        props,
        "bus_index",
        "Program Bus",
        OBS_COMBO_TYPE_LIST,
        OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(list, "Program 1 (Streaming / Tradicional)", 0);
    obs_property_list_add_int(list, "Program 2 (Circuito Cerrado / Ulanzi D200)", 1);
    return props;
}

void dual_bus_source_defaults(obs_data_t *settings)
{
    obs_data_set_default_int(settings, "bus_index", 1);
}

uint32_t dual_bus_source_get_width(void *)
{
    struct obs_video_info ovi = {};
    if (obs_get_video_info(&ovi)) {
        return ovi.base_width;
    }
    return 1920;
}

uint32_t dual_bus_source_get_height(void *)
{
    struct obs_video_info ovi = {};
    if (obs_get_video_info(&ovi)) {
        return ovi.base_height;
    }
    return 1080;
}

void dual_bus_source_video_render(void *data, gs_effect_t *effect)
{
    auto *ctx = static_cast<DualBusSourceData *>(data);
    if (!g_manager || ctx->rendering.exchange(true)) {
        return;
    }

    ProgramBus *bus = (ctx->busIndex == 0) ? g_manager->bus1() : g_manager->bus2();
    obs_view_t *view = bus ? bus->view() : nullptr;

    if (view) {
        const uint32_t w = dual_bus_source_get_width(data);
        const uint32_t h = dual_bus_source_get_height(data);

        if (!ctx->texrender) {
            ctx->texrender = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
        }

        if (ctx->texrender && gs_texrender_begin(ctx->texrender, w, h)) {
            struct vec4 clearColor;
            vec4_zero(&clearColor);
            gs_clear(GS_CLEAR_COLOR, &clearColor, 0.0f, 0);
            gs_ortho(0.0f, static_cast<float>(w), 0.0f, static_cast<float>(h), -100.0f, 100.0f);
            obs_view_render(view);
            gs_texrender_end(ctx->texrender);

            gs_texture_t *tex = gs_texrender_get_texture(ctx->texrender);
            if (tex) {
                gs_effect_t *defaultEffect = effect ? effect : obs_get_base_effect(OBS_EFFECT_DEFAULT);
                if (defaultEffect) {
                    gs_eparam_t *imageParam = gs_effect_get_param_by_name(defaultEffect, "image");
                    gs_effect_set_texture(imageParam, tex);
                    while (gs_effect_loop(defaultEffect, "Draw")) {
                        gs_draw_sprite(tex, 0, w, h);
                    }
                }
            }
        }
    }

    ctx->rendering.store(false);
}

} // namespace

void registerDualBusSource(DualProgramManager *manager)
{
    g_manager = manager;

    static struct obs_source_info info = {};
    info.id = "obs_dual_program_bus_source";
    info.type = OBS_SOURCE_TYPE_INPUT;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = dual_bus_source_get_name;
    info.create = dual_bus_source_create;
    info.destroy = dual_bus_source_destroy;
    info.update = dual_bus_source_update;
    info.get_defaults = dual_bus_source_defaults;
    info.get_properties = dual_bus_source_properties;
    info.get_width = dual_bus_source_get_width;
    info.get_height = dual_bus_source_get_height;
    info.video_render = dual_bus_source_video_render;
    info.icon_type = OBS_ICON_TYPE_CUSTOM;

    obs_register_source(&info);
}

} // namespace DualProgram
