#include "StingerStudioDialog.h"
#include "StingerTransition.h"
#include "StingerRenderer.h"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QMainWindow>
#include <QPointer>

#include <atomic>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-stinger-studio", "en-US")

static QPointer<StingerStudioDialog> g_studio_dialog;
static std::atomic<bool> g_frontend_loaded{false};

bool stinger_is_frontend_loaded()
{
    return g_frontend_loaded.load(std::memory_order_acquire);
}

static void on_stinger_frontend_event(obs_frontend_event event, void *)
{
    if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
        g_frontend_loaded.store(true, std::memory_order_release);
    } else if (event == OBS_FRONTEND_EVENT_EXIT) {
        g_frontend_loaded.store(false, std::memory_order_release);
    }
}

EXPORT const char *obs_module_name(void)
{
    return "OBS Stinger Studio";
}

EXPORT const char *obs_module_description(void)
{
    return "Real-time GPU procedural stinger and transition creator with Glitch/VHS/Grunge FX, animated logos, and synthesized SFX.";
}

EXPORT const char *obs_module_author(void)
{
    return "Marek (Plexus Forge)";
}

std::string stinger_effect_path()
{
    char *path = obs_module_file("effects/stinger_studio.effect");
    const std::string out = path ? path : "";
    bfree(path);
    return out;
}

void stinger_open_studio_editor(obs_source_t *focus_transition)
{
    stinger_shader_warmup_start(stinger_effect_path().c_str());
    auto *parent = static_cast<QMainWindow *>(obs_frontend_get_main_window());
    if (!g_studio_dialog) {
        g_studio_dialog = new StingerStudioDialog(stinger_effect_path(), parent);
        g_studio_dialog->setAttribute(Qt::WA_DeleteOnClose, true);
    }
    g_studio_dialog->refresh_transitions(focus_transition);
    g_studio_dialog->show();
    g_studio_dialog->raise();
    g_studio_dialog->activateWindow();
}

static void on_tools_menu_clicked(void *)
{
    stinger_open_studio_editor(nullptr);
}

bool obs_module_load(void)
{
    g_frontend_loaded.store(false, std::memory_order_release);
    stinger_register_transition();
    obs_frontend_add_event_callback(on_stinger_frontend_event, nullptr);
    obs_frontend_add_tools_menu_item("Stinger Studio", on_tools_menu_clicked, nullptr);
    blog(LOG_INFO, "[obs-stinger-studio] Loaded Stinger Studio v1.3.1 (Tools -> Stinger Studio; Scene Transitions -> + -> Stinger Studio)");
    return true;
}

void obs_module_unload(void)
{
    g_frontend_loaded.store(false, std::memory_order_release);
    obs_frontend_remove_event_callback(on_stinger_frontend_event, nullptr);
    stinger_shader_warmup_stop();
    if (g_studio_dialog) {
        g_studio_dialog->close_without_asking();
        g_studio_dialog = nullptr;
    }
}
