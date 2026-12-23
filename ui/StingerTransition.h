#pragma once

#include "StingerFonts.h"
#include <obs-module.h>
#include <QImage>
#include <QJsonObject>
#include <QString>
#include <string>

#define STINGER_SOURCE_ID "plexus_stinger_studio"

/// Extracts a `StingerBrandSpec` from a validated recipe JSON object.
StingerBrandSpec stinger_brand_spec_from_json(const QJsonObject &obj);

/// Renders the optional logo and styled tagline into one RGBA8888 image, sharp enough for a 4K canvas.
/// Returns a null QImage if both logo_path and tagline are empty/invalid.
QImage stinger_build_brand_image(const StingerBrandSpec &spec);

/// Convenience wrapper for default font/chrome tagline rendering.
QImage stinger_build_brand_image(const QString &logo_path, const QString &tagline);

/// Reads the current sanitized recipe JSON from an OBS Stinger Studio transition source.
std::string stinger_get_source_recipe_json(obs_source_t *transition);

/// Writes a recipe JSON into an OBS Stinger Studio transition source and triggers update.
void stinger_apply_recipe_to_source(obs_source_t *transition, const std::string &recipe_json);

/// Full path of stinger_studio.effect, or empty if it is missing (implemented in module_entry.cpp).
std::string stinger_effect_path();

/// True after OBS fires OBS_FRONTEND_EVENT_FINISHED_LOADING (implemented in module_entry.cpp).
bool stinger_is_frontend_loaded();

/// Opens the Qt6 Stinger Studio Editor (implemented in module_entry.cpp).
void stinger_open_studio_editor(obs_source_t *focus_transition);

/// Cleanly accepts any open OBS Properties dialog for this Stinger Studio transition so closing it
/// cannot roll back newly applied settings via OBS's stale oldSettings snapshot.
void stinger_accept_open_properties_dialogs(obs_source_t *transition);

/// Registers the `plexus_stinger_studio` OBS transition source type.
void stinger_register_transition();
