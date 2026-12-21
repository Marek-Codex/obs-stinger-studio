#include "StingerStudioDialog.h"
#include "StingerTransition.h"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QMainWindow>
#include <QPointer>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-stinger-studio", "en-US")

static QPointer<StingerStudioDialog> g_studio_dialog;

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

void stinger_open_studio_editor(obs_source_t *focus_transition)
{
    auto *parent = static_cast<QMainWindow *>(obs_frontend_get_main_window());
    if (!g_studio_dialog) {
        g_studio_dialog = new StingerStudioDialog(parent);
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
    stinger_register_transition();
    obs_frontend_add_tools_menu_item("Stinger Studio", on_tools_menu_clicked, nullptr);
    blog(LOG_INFO, "[obs-stinger-studio] Loaded Stinger Studio v1.0.0 (Tools -> Stinger Studio; Scene Transitions -> + -> Stinger Studio)");
    return true;
}

void obs_module_unload(void)
{
    if (g_studio_dialog) {
        g_studio_dialog->close();
        g_studio_dialog = nullptr;
    }
}
