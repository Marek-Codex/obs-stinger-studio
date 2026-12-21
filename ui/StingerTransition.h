#pragma once

#include <obs-module.h>
#include <QImage>
#include <QString>
#include <string>

#define STINGER_SOURCE_ID "plexus_stinger_studio"

/// Renders the optional logo and tagline into one RGBA8888 image, sharp enough for a 4K canvas.
/// Returns a null QImage if both logo_path and tagline are empty/invalid.
QImage stinger_build_brand_image(const QString &logo_path, const QString &tagline);

/// Reads the current sanitized recipe JSON from an OBS Stinger Studio transition source.
std::string stinger_get_source_recipe_json(obs_source_t *transition);

/// Writes a recipe JSON into an OBS Stinger Studio transition source and triggers update.
void stinger_apply_recipe_to_source(obs_source_t *transition, const std::string &recipe_json);

/// Full path of stinger_studio.effect, or empty if it is missing (implemented in module_entry.cpp).
std::string stinger_effect_path();

/// Opens the Qt6 Stinger Studio Editor (implemented in module_entry.cpp).
void stinger_open_studio_editor(obs_source_t *focus_transition);

/// Registers the `plexus_stinger_studio` OBS transition source type.
void stinger_register_transition();
