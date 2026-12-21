#pragma once

#include "StingerPreview.h"

#include <obs-frontend-api.h>
#include <obs.h>

#include <QDialog>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>

#include <functional>
#include <memory>
#include <vector>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QVBoxLayout;
class StudioCombo;
class StudioPreview;
class StudioTile;
class StudioTimeline;

// The editor. m_recipe is the single source of truth: every control reads from it through m_sync
// and writes to it through edit().
class StingerStudioDialog : public QDialog {
    Q_OBJECT
public:
    explicit StingerStudioDialog(const std::string &effect_path, QWidget *parent = nullptr);
    ~StingerStudioDialog() override;

    // Updates the transition list. With a focus transition, switches to it; otherwise keeps the
    // current selection and any edits in progress.
    void refresh_transitions(obs_source_t *focus_transition = nullptr);
    void show_page(int index);
    void pause_at(float t);
    void load_preset(const QString &id);
    void close_without_asking();
    const std::string &recipe_json() const { return m_json; }

protected:
    void closeEvent(QCloseEvent *e) override;
    void hideEvent(QHideEvent *e) override;
    void showEvent(QShowEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void reject() override;

private:
    struct Tile {
        StudioTile *widget = nullptr;
        QJsonObject preset;  // empty for style tiles, which follow the current recipe
        QString style;
        bool stale = true;
    };

    // Layout
    QWidget *build_top_bar();
    QWidget *build_stage();
    QWidget *build_presets_page();
    QWidget *build_style_page();
    QWidget *build_effects_page();
    QWidget *build_brand_page();
    QWidget *build_sound_page();
    QWidget *build_footer();
    void add_tile(StudioTile *tile, const QJsonObject &preset, const QString &style);
    void apply_theme();

    // Controls bound to a recipe key
    QWidget *add_slider(QVBoxLayout *page, const QString &key, const QString &label, const QString &tip, int lo,
                        int hi, double scale, const std::function<QString(int)> &text);
    QWidget *add_percent(QVBoxLayout *page, const QString &key, const QString &label, const QString &tip);
    QWidget *add_choice(QVBoxLayout *page, const QString &key, const QString &label, const QStringList &ids,
                        const QStringList &names);
    QPushButton *add_color(const QString &key, const QString &label);

    // Recipe
    // Pass sync_controls when the edit does not come from the control bound to that key.
    void edit(const QString &key, const QJsonValue &value, bool sync_controls = false);
    void replace_recipe(const QJsonObject &recipe, bool undoable);
    void push_undo(const QString &key);
    void step_history(QVector<QJsonObject> &from, QVector<QJsonObject> &to);
    void recipe_changed(bool sync_controls);
    void rebuild_brand();
    void choose_tagline_font();
    void randomize();
    void mark_preset(const QString &id);
    void pick_color(const QString &key);
    QJsonObject keep_brand(QJsonObject recipe) const;

    // Playback
    void tick();
    void tick_tiles();
    void set_playing(bool playing);
    void restart();
    void refresh_waveform();
    void play_sfx();
    void stop_sfx();
    void apply_preview_scenes();
    void refresh_scenes();
    float still_time(const QJsonObject &recipe) const;

    // OBS
    static void on_frontend_event(enum obs_frontend_event event, void *data);
    void load_selected_transition();
    bool resolve_unsaved();
    bool apply_to_obs();
    void set_dirty(bool dirty);
    void set_status(const QString &text, const char *tone);
    void import_recipe();
    void export_recipe();

    std::unique_ptr<StingerPreviewEngine> m_engine;
    std::unique_ptr<StingerPreviewEngine> m_tile_engine;

    QJsonObject m_recipe;
    QJsonObject m_defaults;
    std::string m_json; // m_recipe, validated and serialized
    QVector<QJsonObject> m_undo, m_redo;
    QString m_last_key;
    QElapsedTimer m_last_edit;
    QVector<std::function<void()>> m_sync;
    bool m_syncing = false;
    bool m_dirty = false;

    QTimer m_timer, m_tile_timer, m_settle_timer;
    QElapsedTimer m_clock;
    float m_t = 0.0f;
    bool m_playing = true;
    bool m_frame_stale = true;
    double m_speed = 1.0;

    QVector<Tile> m_tiles;
    int m_hover = -1;
    bool m_hover_primed = false;
    QElapsedTimer m_hover_clock;

    std::vector<uint8_t> m_wav;
    QString m_wave_key;

    StudioCombo *m_transition_combo = nullptr;
    QStringList m_transition_names;
    int m_transition_index = -1;
    QLabel *m_status = nullptr;
    QPushButton *m_undo_btn = nullptr;
    QPushButton *m_redo_btn = nullptr;
    StudioPreview *m_preview = nullptr;
    StudioTimeline *m_timeline = nullptr;
    QPushButton *m_play_btn = nullptr;
    QCheckBox *m_loop = nullptr;
    QCheckBox *m_sound = nullptr;
    QLabel *m_time_label = nullptr;
    StudioCombo *m_scene_a = nullptr;
    StudioCombo *m_scene_b = nullptr;
    QSpinBox *m_duration = nullptr;
    QTabWidget *m_tabs = nullptr;
    QWidget *m_angle_row = nullptr;
    QWidget *m_layers_row = nullptr;
    QWidget *m_softness_row = nullptr;
    QWidget *m_iris_row = nullptr;
    QWidget *m_wav_row = nullptr;
    QLineEdit *m_logo_edit = nullptr;
    QLabel *m_logo_error = nullptr;
    QPushButton *m_font_btn = nullptr;
    QWidget *m_tagline_color_row = nullptr;
    QCheckBox *m_sample_logo = nullptr;
    QCheckBox *m_sync_duration = nullptr;
};
