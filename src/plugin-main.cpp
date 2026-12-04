#include "core/dual-program-manager.h"
#include "core/dual-bus-source.h"
#include "ui/dual-program-dock.h"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QMainWindow>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-dual-program", "en-US")

namespace {

DualProgram::DualProgramManager *g_manager = nullptr;
DualProgram::DualProgramDock *g_dock = nullptr;

void on_frontend_event(enum obs_frontend_event event, void *)
{
    if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
        if (!g_manager) {
            g_manager = new DualProgram::DualProgramManager(nullptr);
        }
        g_manager->initialize();
        if (!g_dock) {
            auto *mainWin = static_cast<QMainWindow *>(obs_frontend_get_main_window());
            g_dock = new DualProgram::DualProgramDock(g_manager, mainWin);
            obs_frontend_add_dock_by_id(
                "obs-dual-program-dock",
                "Dual Program (Stream & Circuito Cerrado)",
                g_dock);
        }
        return;
    }

    if (g_manager) {
        g_manager->onObsFrontendEvent(event);
    }
}

void on_save_callback(obs_data_t *, bool saving, void *)
{
    if (g_manager) {
        if (saving) {
            g_manager->saveConfig();
        } else {
            g_manager->loadConfig();
            if (g_dock) {
                g_dock->refreshAll();
            }
        }
    }
}

} // namespace

const char *obs_module_name(void)
{
    return "OBS Dual Program (Stream & CCTV + Ulanzi D200)";
}

const char *obs_module_description(void)
{
    return "Doble Program independiente para Streaming y Circuito Cerrado con control tradicional, Ulanzi D200 y Downstream Keyer.";
}

bool obs_module_load(void)
{
    blog(LOG_INFO, "[obs-dual-program] Loading OBS Dual Program plugin v1.0.0");

    g_manager = new DualProgram::DualProgramManager(nullptr);
    DualProgram::registerDualBusSource(g_manager);

    obs_frontend_add_event_callback(on_frontend_event, nullptr);
    obs_frontend_add_save_callback(on_save_callback, nullptr);
    return true;
}

void obs_module_post_load(void)
{
    // Initialization of buses and UI dock completes on OBS_FRONTEND_EVENT_FINISHED_LOADING
}

void obs_module_unload(void)
{
    obs_frontend_remove_event_callback(on_frontend_event, nullptr);
    obs_frontend_remove_save_callback(on_save_callback, nullptr);

    if (g_dock) {
        obs_frontend_remove_dock("obs-dual-program-dock");
        g_dock = nullptr;
    }

    if (g_manager) {
        g_manager->shutdown();
        delete g_manager;
        g_manager = nullptr;
    }

    blog(LOG_INFO, "[obs-dual-program] Unloaded");
}
