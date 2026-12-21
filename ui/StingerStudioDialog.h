#pragma once

#include <obs.h>

#include <QDialog>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QTimer>
#include <QVector>
#include <QWidget>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QSpinBox;

class StingerPreviewWidget : public QWidget {
    Q_OBJECT
public:
    explicit StingerPreviewWidget(QWidget *parent = nullptr);
    void set_frame(const QImage &img, float t, float cut_point, float hold_start, float hold_end);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QImage m_frame;
    float m_t = 0.5f;
    float m_cut_point = 0.5f;
    float m_hold_start = 0.375f;
    float m_hold_end = 0.625f;
};

class StingerStudioDialog : public QDialog {
    Q_OBJECT
public:
    explicit StingerStudioDialog(QWidget *parent = nullptr);
    ~StingerStudioDialog() override;

    void refresh_transitions(obs_source_t *focus_transition = nullptr);

private:
    void build_ui();
    void apply_smoke_theme();
    void load_presets();
    void load_recipe_object(const QJsonObject &obj, bool rebuild_brand);
    QJsonObject current_recipe_object() const;
    std::string current_recipe_json() const;
    void sync_widgets_from_recipe();
    void on_recipe_edited(bool rebuild_brand = false);
    void render_preview_now();
    void update_color_button(QPushButton *btn, const QString &hex);
    void pick_color(QString &target, QPushButton *btn);
    void preview_sfx();
    void stop_sfx();
    void apply_to_selected_transition();
    void import_preset_json();
    void export_preset_json();
    void reset_to_default();

    QComboBox *m_transition_combo = nullptr;
    QLabel *m_status_badge = nullptr;
    QCheckBox *m_sync_duration_cb = nullptr;
    QVector<QString> m_transition_names;

    StingerPreviewWidget *m_preview = nullptr;
    QPushButton *m_play_btn = nullptr;
    QCheckBox *m_loop_cb = nullptr;
    QSpinBox *m_duration_spin = nullptr;
    QSlider *m_timeline = nullptr;
    QLabel *m_time_label = nullptr;
    QTimer m_anim_timer;
    bool m_playing = true;
    float m_t = 0.5f;
    qint64 m_last_tick_ms = 0;
    QImage m_brand_image;
    std::vector<uint8_t> m_preview_rgba;
    std::vector<uint8_t> m_sfx_wav_buf;

    QJsonArray m_presets;
    QVector<QPushButton *> m_preset_buttons;

    QJsonObject m_recipe;
    QString m_col_primary = "#0B0C0E";
    QString m_col_secondary = "#17181C";
    QString m_col_accent = "#3CA0FF";
    bool m_updating_ui = false;

    // Tab 1: Motion & Timing
    QComboBox *m_style_combo = nullptr;
    QComboBox *m_easing_combo = nullptr;
    QSlider *m_angle_slider = nullptr;
    QLabel *m_angle_val = nullptr;
    QSpinBox *m_layers_spin = nullptr;
    QSlider *m_softness_slider = nullptr;
    QLabel *m_softness_val = nullptr;
    QComboBox *m_iris_combo = nullptr;
    QSlider *m_cut_slider = nullptr;
    QLabel *m_cut_val = nullptr;
    QSlider *m_hold_slider = nullptr;
    QLabel *m_hold_val = nullptr;

    // Tab 2: Visual FX (8 stackable modifiers)
    QSlider *m_glitch_slider = nullptr;
    QLabel *m_glitch_val = nullptr;
    QSlider *m_vhs_slider = nullptr;
    QLabel *m_vhs_val = nullptr;
    QSlider *m_chroma_slider = nullptr;
    QLabel *m_chroma_val = nullptr;
    QSlider *m_grunge_slider = nullptr;
    QLabel *m_grunge_val = nullptr;
    QSlider *m_glow_slider = nullptr;
    QLabel *m_glow_val = nullptr;
    QSlider *m_anamorphic_slider = nullptr;
    QLabel *m_anamorphic_val = nullptr;
    QSlider *m_halftone_slider = nullptr;
    QLabel *m_halftone_val = nullptr;
    QSlider *m_particles_slider = nullptr;
    QLabel *m_particles_val = nullptr;

    // Tab 3: Brand & Colors
    QPushButton *m_pri_btn = nullptr;
    QPushButton *m_sec_btn = nullptr;
    QPushButton *m_acc_btn = nullptr;
    QLineEdit *m_logo_edit = nullptr;
    QSlider *m_logo_scale_slider = nullptr;
    QLabel *m_logo_scale_val = nullptr;
    QComboBox *m_logo_anim_combo = nullptr;
    QComboBox *m_brand_frame_combo = nullptr;
    QSlider *m_logo_glow_slider = nullptr;
    QLabel *m_logo_glow_val = nullptr;
    QSlider *m_logo_sheen_slider = nullptr;
    QLabel *m_logo_sheen_val = nullptr;
    QLineEdit *m_tagline_edit = nullptr;

    // Tab 4: Audio & Presets
    QComboBox *m_sfx_combo = nullptr;
    QLineEdit *m_wav_edit = nullptr;
    QSlider *m_sfx_vol_slider = nullptr;
    QLabel *m_sfx_vol_val = nullptr;
    QSlider *m_sfx_pitch_slider = nullptr;
    QLabel *m_sfx_pitch_val = nullptr;
    QComboBox *m_audio_fade_combo = nullptr;
};
