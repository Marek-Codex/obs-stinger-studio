#include "StingerStudioDialog.h"
#include "StingerTransition.h"
#include "stinger_ffi.h"

#include <obs-frontend-api.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {

constexpr uint32_t kPreviewW = 480;
constexpr uint32_t kPreviewH = 270;

std::string take_cstr(char *ptr)
{
    if (!ptr)
        return "{}";
    std::string out(ptr);
    stinger_free_string(ptr);
    return out;
}

QString style_id_from_index(int i)
{
    static const char *kIds[] = {
        "ribbon_slash",    "blast_doors",    "kinetic_chevrons", "cyber_tear",
        "liquid_wave",     "geometric_iris", "venetian_slats",   "whip_pan",
        "pixel_mosaic",    "grunge_matte",   "shatter_glass",    "crt_power_off",
        "ink_bloom",       "radial_radar",
    };
    return (i >= 0 && i < 14) ? kIds[i] : kIds[0];
}

int index_from_style_id(const QString &id)
{
    for (int i = 0; i < 14; i++) {
        if (style_id_from_index(i) == id)
            return i;
    }
    return 0;
}

QString easing_id_from_index(int i)
{
    static const char *kIds[] = {"snappy_expo", "back_overshoot", "smooth_cubic", "elastic", "linear"};
    return (i >= 0 && i < 5) ? kIds[i] : kIds[0];
}

int index_from_easing_id(const QString &id)
{
    for (int i = 0; i < 5; i++) {
        if (easing_id_from_index(i) == id)
            return i;
    }
    return 0;
}

QString logo_anim_id_from_index(int i)
{
    static const char *kIds[] = {"none", "pop", "slide", "spin", "glitch_in", "fade_pulse", "zoom_impact"};
    return (i >= 0 && i < 7) ? kIds[i] : kIds[1];
}

int index_from_logo_anim_id(const QString &id)
{
    for (int i = 0; i < 7; i++) {
        if (logo_anim_id_from_index(i) == id)
            return i;
    }
    return 1;
}

QString frame_id_from_index(int i)
{
    static const char *kIds[] = {"none", "minimal_line", "tech_brackets", "glow_halo", "pulse_ring"};
    return (i >= 0 && i < 5) ? kIds[i] : kIds[0];
}

int index_from_frame_id(const QString &id)
{
    for (int i = 0; i < 5; i++) {
        if (frame_id_from_index(i) == id)
            return i;
    }
    return 0;
}

QString sfx_id_from_index(int i)
{
    static const char *kIds[] = {"none",          "air_whoosh",    "sub_impact",
                                 "cyber_zap",     "vhs_static",    "shutter_clack",
                                 "grunge_rumble", "soft_swish",    "crt_zap",
                                 "glass_shatter", "custom_wav"};
    return (i >= 0 && i < 11) ? kIds[i] : kIds[1];
}

int index_from_sfx_id(const QString &id)
{
    for (int i = 0; i < 11; i++) {
        if (sfx_id_from_index(i) == id)
            return i;
    }
    return 1;
}

QString fade_id_from_index(int i)
{
    static const char *kIds[] = {"crossfade", "fade_out_fade_in", "cut_at_peak"};
    return (i >= 0 && i < 3) ? kIds[i] : kIds[0];
}

int index_from_fade_id(const QString &id)
{
    for (int i = 0; i < 3; i++) {
        if (fade_id_from_index(i) == id)
            return i;
    }
    return 0;
}

int iris_sides_from_index(int i)
{
    static const int kSides[] = {0, 3, 4, 6, 8};
    return (i >= 0 && i < 5) ? kSides[i] : 6;
}

int index_from_iris_sides(int sides)
{
    static const int kSides[] = {0, 3, 4, 6, 8};
    for (int i = 0; i < 5; i++) {
        if (kSides[i] == sides)
            return i;
    }
    return 3;
}

obs_source_t *find_transition_by_name(const QString &target_name)
{
    if (target_name.isEmpty())
        return nullptr;
    struct obs_frontend_source_list list{};
    obs_frontend_get_transitions(&list);
    obs_source_t *found = nullptr;
    for (size_t i = 0; i < list.sources.num; i++) {
        obs_source_t *src = list.sources.array[i];
        if (!src)
            continue;
        const char *id = obs_source_get_id(src);
        const char *name = obs_source_get_name(src);
        if (id && strcmp(id, STINGER_SOURCE_ID) == 0 && name &&
            QString::fromUtf8(name) == target_name) {
            found = obs_source_get_ref(src);
            break;
        }
    }
    obs_frontend_source_list_free(&list);
    return found;
}

QWidget *make_slider_row(QSlider *slider, QLabel *val_label)
{
    auto *w = new QWidget();
    auto *l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(10);
    l->addWidget(slider, 1);
    val_label->setMinimumWidth(52);
    val_label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    val_label->setObjectName("MonoValue");
    l->addWidget(val_label);
    return w;
}

} // namespace

StingerPreviewWidget::StingerPreviewWidget(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(440, 248);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void StingerPreviewWidget::set_frame(const QImage &img, float t, float cut_point,
                                     float hold_start, float hold_end)
{
    m_frame = img;
    m_t = std::clamp(t, 0.0f, 1.0f);
    m_cut_point = std::clamp(cut_point, 0.25f, 0.75f);
    m_hold_start = std::clamp(hold_start, 0.0f, m_cut_point);
    m_hold_end = std::clamp(hold_end, m_cut_point, 1.0f);
    update();
}

void StingerPreviewWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    p.fillRect(rect(), QColor("#0B0C0E"));

    const float view_aspect = static_cast<float>(width()) / std::max(1, height());
    const float target_aspect = 16.0f / 9.0f;
    QRectF draw_rect;
    if (view_aspect > target_aspect) {
        float h = static_cast<float>(height()) - 8.0f;
        float w = h * target_aspect;
        draw_rect = QRectF((width() - w) * 0.5f, 4.0f, w, h);
    } else {
        float w = static_cast<float>(width()) - 8.0f;
        float h = w / target_aspect;
        draw_rect = QRectF(4.0f, (height() - h) * 0.5f, w, h);
    }

    p.setPen(QPen(QColor(255, 255, 255, 22), 1.0));
    p.drawRoundedRect(draw_rect.adjusted(-0.5, -0.5, 0.5, 0.5), 8.0, 8.0);

    if (!m_frame.isNull()) {
        p.drawImage(draw_rect, m_frame);
    }

    // Scene A / Scene B pill
    const bool show_b = m_t >= m_cut_point;
    QRectF badge(draw_rect.left() + 10.0, draw_rect.top() + 10.0, 74.0, 22.0);
    p.setBrush(show_b ? QColor(160, 60, 255, 195) : QColor(60, 160, 255, 195));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(badge, 6.0, 6.0);
    p.setPen(show_b ? QColor("#ECEDEF") : QColor("#06121F"));
    QFont f("Segoe UI", 8, QFont::Bold);
    p.setFont(f);
    p.drawText(badge, Qt::AlignCenter, show_b ? "SCENE B" : "SCENE A");

    // Live 3-phase pill (IN / HOLD / OUT)
    const bool in_hold = m_t >= m_hold_start && m_t <= m_hold_end && (m_hold_end - m_hold_start) > 0.01f;
    const QString phase_txt = in_hold ? "HOLD" : (m_t < m_hold_start ? "IN" : "OUT");
    QRectF pbadge(draw_rect.right() - 62.0, draw_rect.top() + 10.0, 52.0, 22.0);
    p.setBrush(in_hold ? QColor(240, 179, 90, 210) : QColor(17, 18, 21, 185));
    p.drawRoundedRect(pbadge, 6.0, 6.0);
    p.setPen(in_hold ? QColor("#06121F") : QColor("#A4A7AE"));
    p.drawText(pbadge, Qt::AlignCenter, phase_txt);

    // Timeline bar + translucent Hold Plateau band + amber Cut Point tick
    const float bar_y = static_cast<float>(draw_rect.bottom()) - 5.0f;
    QRectF bar_bg(draw_rect.left(), bar_y, draw_rect.width(), 5.0);
    p.fillRect(bar_bg, QColor(0, 0, 0, 175));

    if (m_hold_end > m_hold_start + 0.005f) {
        const float hx0 = static_cast<float>(draw_rect.left() + draw_rect.width() * m_hold_start);
        const float hx1 = static_cast<float>(draw_rect.left() + draw_rect.width() * m_hold_end);
        p.fillRect(QRectF(hx0, bar_y - 2.0f, hx1 - hx0, 7.0f), QColor(60, 160, 255, 115));
    }

    QRectF bar_fg(draw_rect.left(), bar_y, draw_rect.width() * m_t, 5.0);
    p.fillRect(bar_fg, QColor("#3CA0FF"));
    const float cut_x = static_cast<float>(draw_rect.left() + draw_rect.width() * m_cut_point);
    p.fillRect(QRectF(cut_x - 1.0f, bar_y - 4.0f, 2.0f, 9.0f), QColor("#F0B35A"));
}

StingerStudioDialog::StingerStudioDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Stinger Studio — Plexus Forge");
    resize(1120, 710);
    setMinimumSize(980, 620);
    m_preview_rgba.resize(kPreviewW * kPreviewH * 4, 255);

    load_presets();
    build_ui();
    apply_smoke_theme();

    std::string def_json = take_cstr(stinger_default_recipe_json());
    m_recipe = QJsonDocument::fromJson(QByteArray::fromStdString(def_json)).object();
    sync_widgets_from_recipe();
    m_brand_image = stinger_build_brand_image(m_recipe.value("logo_path").toString(),
                                              m_recipe.value("tagline").toString());
    render_preview_now();

    m_last_tick_ms = QDateTime::currentMSecsSinceEpoch();
    m_anim_timer.setInterval(16);
    connect(&m_anim_timer, &QTimer::timeout, this, [this]() {
        if (!m_playing || !isVisible())
            return;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const float dt_sec = std::clamp((now - m_last_tick_ms) / 1000.0f, 0.0f, 0.1f);
        m_last_tick_ms = now;
        const float dur_sec = std::max(0.3f, m_duration_spin->value() / 1000.0f);
        m_t += dt_sec / dur_sec;
        if (m_t > 1.0f) {
            if (m_loop_cb->isChecked()) {
                m_t = std::fmod(m_t, 1.0f);
            } else {
                m_t = 1.0f;
                m_playing = false;
                m_play_btn->setText("Play");
            }
        }
        m_updating_ui = true;
        m_timeline->setValue(static_cast<int>(std::round(m_t * 1000.0f)));
        m_updating_ui = false;
        render_preview_now();
    });
    m_anim_timer.start();
}

StingerStudioDialog::~StingerStudioDialog()
{
    m_anim_timer.stop();
    stop_sfx();
}

void StingerStudioDialog::load_presets()
{
    std::string raw = take_cstr(stinger_presets_json());
    m_presets = QJsonDocument::fromJson(QByteArray::fromStdString(raw)).array();
}

void StingerStudioDialog::build_ui()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(12);

    // Top bar
    auto *top_bar = new QHBoxLayout();
    auto *title_lbl = new QLabel("STINGER STUDIO");
    title_lbl->setObjectName("TitleLabel");
    top_bar->addWidget(title_lbl);

    auto *ver_chip = new QLabel("v1.1.0");
    ver_chip->setObjectName("VersionChip");
    top_bar->addWidget(ver_chip);

    top_bar->addSpacing(14);
    auto *target_lbl = new QLabel("Transition:");
    target_lbl->setObjectName("MutedLabel");
    top_bar->addWidget(target_lbl);

    m_transition_combo = new QComboBox();
    m_transition_combo->setMinimumWidth(200);
    connect(m_transition_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int idx) {
                if (m_updating_ui || idx < 0 || idx >= m_transition_names.size())
                    return;
                obs_source_t *src = find_transition_by_name(m_transition_names[idx]);
                if (src) {
                    std::string json = stinger_get_source_recipe_json(src);
                    obs_source_release(src);
                    QJsonObject obj = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
                    load_recipe_object(obj, true);
                }
            });
    top_bar->addWidget(m_transition_combo);

    auto *refresh_btn = new QPushButton("Refresh");
    connect(refresh_btn, &QPushButton::clicked, this, [this]() { refresh_transitions(nullptr); });
    top_bar->addWidget(refresh_btn);

    top_bar->addStretch(1);
    m_status_badge = new QLabel("Ready");
    m_status_badge->setObjectName("StatusBadge");
    top_bar->addWidget(m_status_badge);
    root->addLayout(top_bar);

    auto *body = new QHBoxLayout();
    body->setSpacing(14);

    // Left column: Preview + Transport + 14-Preset Grid (2x7)
    auto *left = new QVBoxLayout();
    left->setSpacing(10);

    m_preview = new StingerPreviewWidget();
    left->addWidget(m_preview, 1);

    auto *scrub_row = new QHBoxLayout();
    m_timeline = new QSlider(Qt::Horizontal);
    m_timeline->setRange(0, 1000);
    m_timeline->setValue(500);
    connect(m_timeline, &QSlider::valueChanged, this, [this](int val) {
        if (m_updating_ui)
            return;
        m_playing = false;
        m_play_btn->setText("Play");
        m_t = val / 1000.0f;
        render_preview_now();
    });
    scrub_row->addWidget(m_timeline, 1);

    m_time_label = new QLabel("50% · 700 ms");
    m_time_label->setObjectName("MonoValue");
    m_time_label->setMinimumWidth(112);
    m_time_label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    scrub_row->addWidget(m_time_label);
    left->addLayout(scrub_row);

    auto *transport = new QHBoxLayout();
    m_play_btn = new QPushButton("Pause");
    connect(m_play_btn, &QPushButton::clicked, this, [this]() {
        m_playing = !m_playing;
        m_last_tick_ms = QDateTime::currentMSecsSinceEpoch();
        if (m_playing && m_t >= 0.99f)
            m_t = 0.0f;
        m_play_btn->setText(m_playing ? "Pause" : "Play");
    });
    transport->addWidget(m_play_btn);

    m_loop_cb = new QCheckBox("Loop");
    m_loop_cb->setChecked(true);
    transport->addWidget(m_loop_cb);

    auto *sfx_btn = new QPushButton("Preview SFX");
    connect(sfx_btn, &QPushButton::clicked, this, &StingerStudioDialog::preview_sfx);
    transport->addWidget(sfx_btn);

    transport->addStretch(1);
    auto *dur_lbl = new QLabel("Duration:");
    dur_lbl->setObjectName("MutedLabel");
    transport->addWidget(dur_lbl);
    m_duration_spin = new QSpinBox();
    m_duration_spin->setRange(300, 3000);
    m_duration_spin->setSingleStep(50);
    m_duration_spin->setSuffix(" ms");
    m_duration_spin->setValue(1400);
    connect(m_duration_spin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { on_recipe_edited(false); });
    transport->addWidget(m_duration_spin);
    left->addLayout(transport);

    auto *preset_group = new QGroupBox("Starter Presets (14)");
    auto *preset_grid = new QGridLayout(preset_group);
    preset_grid->setContentsMargins(10, 12, 10, 10);
    preset_grid->setSpacing(6);
    for (int i = 0; i < m_presets.size(); i++) {
        const QJsonObject p = m_presets[i].toObject();
        auto *btn = new QPushButton(p.value("name").toString());
        btn->setToolTip(p.value("description").toString());
        btn->setObjectName("PresetCard");
        connect(btn, &QPushButton::clicked, this, [this, p]() {
            load_recipe_object(p.value("recipe").toObject(), true);
            m_t = 0.0f;
            m_playing = true;
            m_play_btn->setText("Pause");
            m_last_tick_ms = QDateTime::currentMSecsSinceEpoch();
        });
        preset_grid->addWidget(btn, i / 7, i % 7);
        m_preset_buttons.push_back(btn);
    }
    left->addWidget(preset_group);
    body->addLayout(left, 6);

    // Right column: 4-tab inspector
    auto *tabs = new QTabWidget();
    tabs->setMinimumWidth(405);

    // Tab 1: Motion & Timing
    auto *tab_motion = new QWidget();
    auto *mf = new QFormLayout(tab_motion);
    mf->setSpacing(11);
    mf->setContentsMargins(14, 16, 14, 14);

    m_style_combo = new QComboBox();
    m_style_combo->addItems({"Ribbon Slash", "Blast Doors", "Kinetic Chevrons", "Cyber Tear",
                             "Liquid Wave", "Geometric Iris", "Venetian Slats", "Whip Pan + Blur",
                             "Pixel Mosaic", "Grunge Matte", "Shatter Glass", "CRT Power Off",
                             "Ink Bloom", "Radial Radar"});
    connect(m_style_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { on_recipe_edited(false); });
    mf->addRow("Style", m_style_combo);

    m_easing_combo = new QComboBox();
    m_easing_combo->addItems({"Snappy Expo", "Back Overshoot", "Smooth Cubic", "Elastic", "Linear"});
    connect(m_easing_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { on_recipe_edited(false); });
    mf->addRow("Easing Curve", m_easing_combo);

    m_hold_slider = new QSlider(Qt::Horizontal);
    m_hold_slider->setRange(0, 1000);
    m_hold_slider->setSingleStep(25);
    m_hold_val = new QLabel("350 ms");
    connect(m_hold_slider, &QSlider::valueChanged, this, [this](int) { on_recipe_edited(false); });
    mf->addRow("Logo Hold Time", make_slider_row(m_hold_slider, m_hold_val));

    m_angle_slider = new QSlider(Qt::Horizontal);
    m_angle_slider->setRange(0, 360);
    m_angle_val = new QLabel("24°");
    connect(m_angle_slider, &QSlider::valueChanged, this, [this](int) { on_recipe_edited(false); });
    mf->addRow("Sweep Angle", make_slider_row(m_angle_slider, m_angle_val));

    m_layers_spin = new QSpinBox();
    m_layers_spin->setRange(1, 5);
    connect(m_layers_spin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int) { on_recipe_edited(false); });
    mf->addRow("Layers / Bands", m_layers_spin);

    m_softness_slider = new QSlider(Qt::Horizontal);
    m_softness_slider->setRange(0, 100);
    m_softness_val = new QLabel("8%");
    connect(m_softness_slider, &QSlider::valueChanged, this,
            [this](int) { on_recipe_edited(false); });
    mf->addRow("Edge Softness", make_slider_row(m_softness_slider, m_softness_val));

    m_iris_combo = new QComboBox();
    m_iris_combo->addItems({"Circle", "Triangle", "Diamond", "Hexagon", "Octagon"});
    connect(m_iris_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { on_recipe_edited(false); });
    mf->addRow("Iris Shape", m_iris_combo);

    m_cut_slider = new QSlider(Qt::Horizontal);
    m_cut_slider->setRange(25, 75);
    m_cut_val = new QLabel("50%");
    connect(m_cut_slider, &QSlider::valueChanged, this, [this](int) { on_recipe_edited(false); });
    mf->addRow("Cut Point", make_slider_row(m_cut_slider, m_cut_val));

    auto *tip = new QLabel(
        "Blue band = full-coverage HOLD plateau (up to 1000 ms) so your logo hangs cleanly "
        "while Scene A swaps to Scene B at the amber tick.");
    tip->setWordWrap(true);
    tip->setObjectName("MutedLabel");
    mf->addRow(tip);
    tabs->addTab(tab_motion, "Motion");

    // Tab 2: 8 Stackable Visual FX
    auto *tab_fx = new QWidget();
    auto *ff = new QFormLayout(tab_fx);
    ff->setSpacing(11);
    ff->setContentsMargins(14, 16, 14, 14);

    m_glitch_slider = new QSlider(Qt::Horizontal);
    m_glitch_slider->setRange(0, 100);
    m_glitch_val = new QLabel("0%");
    connect(m_glitch_slider, &QSlider::valueChanged, this, [this](int) { on_recipe_edited(false); });
    ff->addRow("Glitch & Tear", make_slider_row(m_glitch_slider, m_glitch_val));

    m_vhs_slider = new QSlider(Qt::Horizontal);
    m_vhs_slider->setRange(0, 100);
    m_vhs_val = new QLabel("0%");
    connect(m_vhs_slider, &QSlider::valueChanged, this, [this](int) { on_recipe_edited(false); });
    ff->addRow("VHS Distortion", make_slider_row(m_vhs_slider, m_vhs_val));

    m_chroma_slider = new QSlider(Qt::Horizontal);
    m_chroma_slider->setRange(0, 100);
    m_chroma_val = new QLabel("16%");
    connect(m_chroma_slider, &QSlider::valueChanged, this, [this](int) { on_recipe_edited(false); });
    ff->addRow("Chromatic Split", make_slider_row(m_chroma_slider, m_chroma_val));

    m_grunge_slider = new QSlider(Qt::Horizontal);
    m_grunge_slider->setRange(0, 100);
    m_grunge_val = new QLabel("14%");
    connect(m_grunge_slider, &QSlider::valueChanged, this, [this](int) { on_recipe_edited(false); });
    ff->addRow("Grunge Grain", make_slider_row(m_grunge_slider, m_grunge_val));

    m_glow_slider = new QSlider(Qt::Horizontal);
    m_glow_slider->setRange(0, 100);
    m_glow_val = new QLabel("72%");
    connect(m_glow_slider, &QSlider::valueChanged, this, [this](int) { on_recipe_edited(false); });
    ff->addRow("Edge Glow / Flash", make_slider_row(m_glow_slider, m_glow_val));

    m_anamorphic_slider = new QSlider(Qt::Horizontal);
    m_anamorphic_slider->setRange(0, 100);
    m_anamorphic_val = new QLabel("30%");
    connect(m_anamorphic_slider, &QSlider::valueChanged, this, [this](int) { on_recipe_edited(false); });
    ff->addRow("Anamorphic Flare", make_slider_row(m_anamorphic_slider, m_anamorphic_val));

    m_halftone_slider = new QSlider(Qt::Horizontal);
    m_halftone_slider->setRange(0, 100);
    m_halftone_val = new QLabel("12%");
    connect(m_halftone_slider, &QSlider::valueChanged, this, [this](int) { on_recipe_edited(false); });
    ff->addRow("Tech Halftone Grid", make_slider_row(m_halftone_slider, m_halftone_val));

    m_particles_slider = new QSlider(Qt::Horizontal);
    m_particles_slider->setRange(0, 100);
    m_particles_val = new QLabel("28%");
    connect(m_particles_slider, &QSlider::valueChanged, this, [this](int) { on_recipe_edited(false); });
    ff->addRow("Ember Sparks", make_slider_row(m_particles_slider, m_particles_val));

    auto *fx_tip = new QLabel(
        "All 8 FX modifiers stack inside one real-time GPU shader pass with 2.5D edge shadows.");
    fx_tip->setWordWrap(true);
    fx_tip->setObjectName("MutedLabel");
    ff->addRow(fx_tip);
    tabs->addTab(tab_fx, "FX (8)");

    // Tab 3: Brand & Colors
    auto *tab_brand = new QWidget();
    auto *bf = new QFormLayout(tab_brand);
    bf->setSpacing(10);
    bf->setContentsMargins(14, 16, 14, 14);

    m_pri_btn = new QPushButton();
    m_sec_btn = new QPushButton();
    m_acc_btn = new QPushButton();
    connect(m_pri_btn, &QPushButton::clicked, this, [this]() { pick_color(m_col_primary, m_pri_btn); });
    connect(m_sec_btn, &QPushButton::clicked, this, [this]() { pick_color(m_col_secondary, m_sec_btn); });
    connect(m_acc_btn, &QPushButton::clicked, this, [this]() { pick_color(m_col_accent, m_acc_btn); });
    bf->addRow("Primary Color", m_pri_btn);
    bf->addRow("Secondary Color", m_sec_btn);
    bf->addRow("Accent / Glow", m_acc_btn);

    auto *logo_row = new QWidget();
    auto *logo_lay = new QHBoxLayout(logo_row);
    logo_lay->setContentsMargins(0, 0, 0, 0);
    m_logo_edit = new QLineEdit();
    m_logo_edit->setPlaceholderText("Optional PNG logo...");
    connect(m_logo_edit, &QLineEdit::editingFinished, this, [this]() { on_recipe_edited(true); });
    auto *browse_logo = new QPushButton("Browse");
    connect(browse_logo, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this, "Select Logo Image", QString(), "Images (*.png *.webp *.jpg *.bmp)");
        if (!path.isEmpty()) {
            m_logo_edit->setText(path);
            on_recipe_edited(true);
        }
    });
    auto *clear_logo = new QPushButton("Clear");
    connect(clear_logo, &QPushButton::clicked, this, [this]() {
        m_logo_edit->clear();
        on_recipe_edited(true);
    });
    logo_lay->addWidget(m_logo_edit, 1);
    logo_lay->addWidget(browse_logo);
    logo_lay->addWidget(clear_logo);
    bf->addRow("Logo PNG", logo_row);

    m_tagline_edit = new QLineEdit();
    m_tagline_edit->setMaxLength(80);
    m_tagline_edit->setPlaceholderText("Optional tagline (e.g. LIVE NOW)");
    connect(m_tagline_edit, &QLineEdit::textEdited, this, [this](const QString &) {
        on_recipe_edited(true);
    });
    bf->addRow("Tagline", m_tagline_edit);

    m_brand_frame_combo = new QComboBox();
    m_brand_frame_combo->addItems({"None", "Minimal Line", "Tech Brackets", "Glow Halo", "Pulse Ring"});
    connect(m_brand_frame_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { on_recipe_edited(false); });
    bf->addRow("Emblem Frame", m_brand_frame_combo);

    m_logo_scale_slider = new QSlider(Qt::Horizontal);
    m_logo_scale_slider->setRange(15, 90);
    m_logo_scale_val = new QLabel("44%");
    connect(m_logo_scale_slider, &QSlider::valueChanged, this,
            [this](int) { on_recipe_edited(false); });
    bf->addRow("Logo Scale", make_slider_row(m_logo_scale_slider, m_logo_scale_val));

    m_logo_anim_combo = new QComboBox();
    m_logo_anim_combo->addItems({"None", "Pop", "Slide", "Spin", "Glitch In", "Fade Pulse", "Zoom Impact"});
    connect(m_logo_anim_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { on_recipe_edited(false); });
    bf->addRow("Logo Animation", m_logo_anim_combo);

    m_logo_glow_slider = new QSlider(Qt::Horizontal);
    m_logo_glow_slider->setRange(0, 100);
    m_logo_glow_val = new QLabel("60%");
    connect(m_logo_glow_slider, &QSlider::valueChanged, this,
            [this](int) { on_recipe_edited(false); });
    bf->addRow("Logo Glow", make_slider_row(m_logo_glow_slider, m_logo_glow_val));

    m_logo_sheen_slider = new QSlider(Qt::Horizontal);
    m_logo_sheen_slider->setRange(0, 100);
    m_logo_sheen_val = new QLabel("65%");
    connect(m_logo_sheen_slider, &QSlider::valueChanged, this,
            [this](int) { on_recipe_edited(false); });
    bf->addRow("Metallic Sheen", make_slider_row(m_logo_sheen_slider, m_logo_sheen_val));
    tabs->addTab(tab_brand, "Brand");

    // Tab 4: Audio & Presets
    auto *tab_audio = new QWidget();
    auto *af = new QFormLayout(tab_audio);
    af->setSpacing(12);
    af->setContentsMargins(14, 16, 14, 14);

    m_sfx_combo = new QComboBox();
    m_sfx_combo->addItems({"None", "Air Whoosh", "Sub Impact", "Cyber Zap", "VHS Static",
                           "Shutter Clack", "Grunge Rumble", "Soft Swish", "CRT Zap",
                           "Glass Shatter", "Custom WAV"});
    connect(m_sfx_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { on_recipe_edited(false); });
    af->addRow("SFX Engine", m_sfx_combo);

    auto *wav_row = new QWidget();
    auto *wav_lay = new QHBoxLayout(wav_row);
    wav_lay->setContentsMargins(0, 0, 0, 0);
    m_wav_edit = new QLineEdit();
    m_wav_edit->setPlaceholderText("Custom .wav (used when Custom WAV selected)");
    connect(m_wav_edit, &QLineEdit::editingFinished, this, [this]() { on_recipe_edited(false); });
    auto *browse_wav = new QPushButton("Browse");
    connect(browse_wav, &QPushButton::clicked, this, [this]() {
        const QString path =
            QFileDialog::getOpenFileName(this, "Select WAV Sound Effect", QString(), "WAV Audio (*.wav)");
        if (!path.isEmpty()) {
            m_wav_edit->setText(path);
            m_sfx_combo->setCurrentIndex(10);
            on_recipe_edited(false);
        }
    });
    wav_lay->addWidget(m_wav_edit, 1);
    wav_lay->addWidget(browse_wav);
    af->addRow("Custom WAV", wav_row);

    m_sfx_vol_slider = new QSlider(Qt::Horizontal);
    m_sfx_vol_slider->setRange(-30, 0);
    m_sfx_vol_val = new QLabel("-6 dB");
    connect(m_sfx_vol_slider, &QSlider::valueChanged, this, [this](int) { on_recipe_edited(false); });
    af->addRow("SFX Volume", make_slider_row(m_sfx_vol_slider, m_sfx_vol_val));

    m_sfx_pitch_slider = new QSlider(Qt::Horizontal);
    m_sfx_pitch_slider->setRange(60, 160);
    m_sfx_pitch_val = new QLabel("1.00×");
    connect(m_sfx_pitch_slider, &QSlider::valueChanged, this,
            [this](int) { on_recipe_edited(false); });
    af->addRow("SFX Pitch", make_slider_row(m_sfx_pitch_slider, m_sfx_pitch_val));

    m_audio_fade_combo = new QComboBox();
    m_audio_fade_combo->addItems({"Crossfade", "Fade Out → Fade In", "Hard Cut at Peak"});
    connect(m_audio_fade_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { on_recipe_edited(false); });
    af->addRow("Scene Audio", m_audio_fade_combo);

    auto *io_row = new QWidget();
    auto *io_lay = new QHBoxLayout(io_row);
    io_lay->setContentsMargins(0, 8, 0, 0);
    auto *import_btn = new QPushButton("Import Preset .json");
    auto *export_btn = new QPushButton("Export Preset .json");
    connect(import_btn, &QPushButton::clicked, this, &StingerStudioDialog::import_preset_json);
    connect(export_btn, &QPushButton::clicked, this, &StingerStudioDialog::export_preset_json);
    io_lay->addWidget(import_btn);
    io_lay->addWidget(export_btn);
    af->addRow("Shareable File", io_row);
    tabs->addTab(tab_audio, "Audio");

    body->addWidget(tabs, 4);
    root->addLayout(body, 1);

    // Footer bar
    auto *footer = new QHBoxLayout();
    auto *reset_btn = new QPushButton("Reset");
    connect(reset_btn, &QPushButton::clicked, this, &StingerStudioDialog::reset_to_default);
    footer->addWidget(reset_btn);

    m_sync_duration_cb = new QCheckBox("Sync OBS transition duration");
    m_sync_duration_cb->setChecked(true);
    footer->addSpacing(10);
    footer->addWidget(m_sync_duration_cb);

    footer->addStretch(1);
    auto *apply_btn = new QPushButton("Apply to OBS");
    connect(apply_btn, &QPushButton::clicked, this, &StingerStudioDialog::apply_to_selected_transition);
    footer->addWidget(apply_btn);

    auto *ok_btn = new QPushButton("OK");
    ok_btn->setObjectName("PrimaryBtn");
    connect(ok_btn, &QPushButton::clicked, this, [this]() {
        apply_to_selected_transition();
        close();
    });
    footer->addWidget(ok_btn);
    root->addLayout(footer);
}

void StingerStudioDialog::apply_smoke_theme()
{
    setStyleSheet(R"(
        QDialog { background: #0B0C0E; color: #ECEDEF; font-family: "Segoe UI Variable Text", "Segoe UI", sans-serif; font-size: 13px; }
        QLabel#TitleLabel { font-size: 15px; font-weight: 700; color: #ECEDEF; letter-spacing: 0.6px; }
        QLabel#VersionChip { background: #1E2024; color: #A4A7AE; border-radius: 6px; padding: 2px 8px; font-size: 11px; font-weight: 600; }
        QLabel#StatusBadge { background: rgba(60, 160, 255, 0.14); color: #3CA0FF; border-radius: 6px; padding: 3px 10px; font-size: 12px; font-weight: 600; }
        QLabel#MutedLabel { color: #7C8088; font-size: 12px; }
        QLabel#MonoValue { color: #A4A7AE; font-family: "Cascadia Mono", Consolas, monospace; font-size: 12px; }
        QGroupBox { background: #111215; border: 1px solid rgba(255,255,255,0.07); border-radius: 10px; margin-top: 8px; font-size: 12px; font-weight: 600; color: #A4A7AE; padding-top: 8px; }
        QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 4px; }
        QTabWidget::pane { background: #111215; border: 1px solid rgba(255,255,255,0.07); border-radius: 10px; top: -1px; }
        QTabBar::tab { background: transparent; color: #A4A7AE; padding: 8px 16px; border-top-left-radius: 8px; border-top-right-radius: 8px; font-weight: 600; }
        QTabBar::tab:selected { background: #111215; color: #ECEDEF; border: 1px solid rgba(255,255,255,0.07); border-bottom: none; }
        QTabBar::tab:hover:!selected { color: #ECEDEF; background: rgba(255,255,255,0.04); }
        QPushButton { background: #17181C; color: #ECEDEF; border: 1px solid rgba(255,255,255,0.12); border-radius: 7px; padding: 6px 12px; font-weight: 500; }
        QPushButton:hover { background: #1E2024; }
        QPushButton#PresetCard { font-size: 11px; padding: 6px 4px; border-radius: 7px; }
        QPushButton#PrimaryBtn { background: #3CA0FF; color: #06121F; border: none; font-weight: 700; padding: 6px 20px; }
        QPushButton#PrimaryBtn:hover { background: #5CB0FF; }
        QComboBox, QSpinBox, QLineEdit { background: #17181C; color: #ECEDEF; border: 1px solid rgba(255,255,255,0.12); border-radius: 7px; padding: 5px 9px; }
        QComboBox:hover, QSpinBox:hover, QLineEdit:hover { background: #1E2024; }
        QComboBox::drop-down { border: none; width: 20px; }
        QComboBox QAbstractItemView { background: #17181C; color: #ECEDEF; border: 1px solid rgba(255,255,255,0.14); selection-background-color: #3CA0FF; selection-color: #06121F; }
        QCheckBox { color: #A4A7AE; spacing: 7px; }
        QCheckBox::indicator { width: 16px; height: 16px; border-radius: 4px; border: 1px solid rgba(255,255,255,0.22); background: #17181C; }
        QCheckBox::indicator:checked { background: #3CA0FF; border-color: #3CA0FF; }
        QSlider::groove:horizontal { height: 4px; background: rgba(255,255,255,0.12); border-radius: 2px; }
        QSlider::sub-page:horizontal { background: #3CA0FF; border-radius: 2px; }
        QSlider::handle:horizontal { width: 14px; height: 14px; margin: -5px 0; background: #ECEDEF; border-radius: 7px; border: 2px solid #3CA0FF; }
    )");
}

void StingerStudioDialog::refresh_transitions(obs_source_t *focus_transition)
{
    m_updating_ui = true;
    m_transition_combo->clear();
    m_transition_names.clear();

    QString focus_name;
    if (focus_transition) {
        const char *fn = obs_source_get_name(focus_transition);
        if (fn)
            focus_name = QString::fromUtf8(fn);
    }

    struct obs_frontend_source_list list{};
    obs_frontend_get_transitions(&list);
    int select_idx = 0;
    for (size_t i = 0; i < list.sources.num; i++) {
        obs_source_t *src = list.sources.array[i];
        if (!src)
            continue;
        const char *id = obs_source_get_id(src);
        const char *name = obs_source_get_name(src);
        if (id && strcmp(id, STINGER_SOURCE_ID) == 0 && name) {
            QString qname = QString::fromUtf8(name);
            if (!focus_name.isEmpty() && qname == focus_name)
                select_idx = m_transition_names.size();
            m_transition_names.push_back(qname);
            m_transition_combo->addItem(qname);
        }
    }
    obs_frontend_source_list_free(&list);

    if (m_transition_names.isEmpty()) {
        m_status_badge->setText("Add via Scene Transitions → + → Stinger Studio");
        m_status_badge->setStyleSheet(
            "background: rgba(160,60,255,0.18); color: #B978FF; border-radius: 6px; padding: 3px 10px; font-size: 11px; font-weight: 600;");
    } else {
        m_transition_combo->setCurrentIndex(select_idx);
        m_status_badge->setText(QString("%1 active").arg(m_transition_names.size()));
        m_status_badge->setStyleSheet(
            "background: rgba(60,160,255,0.14); color: #3CA0FF; border-radius: 6px; padding: 3px 10px; font-size: 12px; font-weight: 600;");
        obs_source_t *src = find_transition_by_name(m_transition_names[select_idx]);
        if (src) {
            std::string json = stinger_get_source_recipe_json(src);
            obs_source_release(src);
            m_recipe = QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
        }
    }
    m_updating_ui = false;
    sync_widgets_from_recipe();
    m_brand_image = stinger_build_brand_image(m_recipe.value("logo_path").toString(),
                                              m_recipe.value("tagline").toString());
    render_preview_now();
}

void StingerStudioDialog::load_recipe_object(const QJsonObject &obj, bool rebuild_brand)
{
    std::string raw = QJsonDocument(obj).toJson(QJsonDocument::Compact).toStdString();
    std::string validated = take_cstr(stinger_validate_recipe_json(raw.c_str()));
    m_recipe = QJsonDocument::fromJson(QByteArray::fromStdString(validated)).object();
    sync_widgets_from_recipe();
    if (rebuild_brand) {
        m_brand_image = stinger_build_brand_image(m_recipe.value("logo_path").toString(),
                                                  m_recipe.value("tagline").toString());
    }
    render_preview_now();
}

QJsonObject StingerStudioDialog::current_recipe_object() const
{
    QJsonObject o;
    o["schema_version"] = 2;
    o["style"] = style_id_from_index(m_style_combo->currentIndex());
    o["easing"] = easing_id_from_index(m_easing_combo->currentIndex());
    o["primary_color"] = m_col_primary;
    o["secondary_color"] = m_col_secondary;
    o["accent_color"] = m_col_accent;
    o["angle_deg"] = m_angle_slider->value();
    o["layers"] = m_layers_spin->value();
    o["softness"] = m_softness_slider->value() / 100.0;
    o["cut_point"] = m_cut_slider->value() / 100.0;
    o["iris_sides"] = iris_sides_from_index(m_iris_combo->currentIndex());
    o["hold_ms"] = m_hold_slider->value();
    o["fx_glitch"] = m_glitch_slider->value() / 100.0;
    o["fx_vhs"] = m_vhs_slider->value() / 100.0;
    o["fx_chromatic"] = m_chroma_slider->value() / 100.0;
    o["fx_grunge"] = m_grunge_slider->value() / 100.0;
    o["fx_glow"] = m_glow_slider->value() / 100.0;
    o["fx_anamorphic"] = m_anamorphic_slider->value() / 100.0;
    o["fx_halftone"] = m_halftone_slider->value() / 100.0;
    o["fx_particles"] = m_particles_slider->value() / 100.0;
    o["logo_path"] = m_logo_edit->text().trimmed();
    o["logo_scale"] = m_logo_scale_slider->value() / 100.0;
    o["logo_anim"] = logo_anim_id_from_index(m_logo_anim_combo->currentIndex());
    o["brand_frame"] = frame_id_from_index(m_brand_frame_combo->currentIndex());
    o["logo_glow"] = m_logo_glow_slider->value() / 100.0;
    o["logo_sheen"] = m_logo_sheen_slider->value() / 100.0;
    o["tagline"] = m_tagline_edit->text().trimmed();
    o["sfx_kind"] = sfx_id_from_index(m_sfx_combo->currentIndex());
    o["sfx_custom_wav_path"] = m_wav_edit->text().trimmed();
    o["sfx_volume_db"] = m_sfx_vol_slider->value();
    o["sfx_pitch"] = m_sfx_pitch_slider->value() / 100.0;
    o["audio_fade_mode"] = fade_id_from_index(m_audio_fade_combo->currentIndex());
    o["recommended_duration_ms"] = m_duration_spin->value();
    return o;
}

std::string StingerStudioDialog::current_recipe_json() const
{
    std::string raw =
        QJsonDocument(current_recipe_object()).toJson(QJsonDocument::Compact).toStdString();
    return take_cstr(stinger_validate_recipe_json(raw.c_str()));
}

void StingerStudioDialog::sync_widgets_from_recipe()
{
    m_updating_ui = true;
    m_style_combo->setCurrentIndex(index_from_style_id(m_recipe.value("style").toString()));
    m_easing_combo->setCurrentIndex(index_from_easing_id(m_recipe.value("easing").toString()));
    m_col_primary = m_recipe.value("primary_color").toString("#0B0C0E");
    m_col_secondary = m_recipe.value("secondary_color").toString("#17181C");
    m_col_accent = m_recipe.value("accent_color").toString("#3CA0FF");
    update_color_button(m_pri_btn, m_col_primary);
    update_color_button(m_sec_btn, m_col_secondary);
    update_color_button(m_acc_btn, m_col_accent);

    m_hold_slider->setValue(m_recipe.value("hold_ms").toInt(350));
    m_angle_slider->setValue(static_cast<int>(std::round(m_recipe.value("angle_deg").toDouble(24))));
    m_layers_spin->setValue(m_recipe.value("layers").toInt(3));
    m_softness_slider->setValue(static_cast<int>(std::round(m_recipe.value("softness").toDouble(0.08) * 100)));
    m_cut_slider->setValue(static_cast<int>(std::round(m_recipe.value("cut_point").toDouble(0.50) * 100)));
    m_iris_combo->setCurrentIndex(index_from_iris_sides(m_recipe.value("iris_sides").toInt(6)));

    m_glitch_slider->setValue(static_cast<int>(std::round(m_recipe.value("fx_glitch").toDouble(0) * 100)));
    m_vhs_slider->setValue(static_cast<int>(std::round(m_recipe.value("fx_vhs").toDouble(0) * 100)));
    m_chroma_slider->setValue(static_cast<int>(std::round(m_recipe.value("fx_chromatic").toDouble(0.16) * 100)));
    m_grunge_slider->setValue(static_cast<int>(std::round(m_recipe.value("fx_grunge").toDouble(0.14) * 100)));
    m_glow_slider->setValue(static_cast<int>(std::round(m_recipe.value("fx_glow").toDouble(0.72) * 100)));
    m_anamorphic_slider->setValue(static_cast<int>(std::round(m_recipe.value("fx_anamorphic").toDouble(0.30) * 100)));
    m_halftone_slider->setValue(static_cast<int>(std::round(m_recipe.value("fx_halftone").toDouble(0.12) * 100)));
    m_particles_slider->setValue(static_cast<int>(std::round(m_recipe.value("fx_particles").toDouble(0.28) * 100)));

    m_logo_edit->setText(m_recipe.value("logo_path").toString());
    m_tagline_edit->setText(m_recipe.value("tagline").toString());
    m_brand_frame_combo->setCurrentIndex(index_from_frame_id(m_recipe.value("brand_frame").toString("none")));
    m_logo_scale_slider->setValue(static_cast<int>(std::round(m_recipe.value("logo_scale").toDouble(0.44) * 100)));
    m_logo_anim_combo->setCurrentIndex(index_from_logo_anim_id(m_recipe.value("logo_anim").toString("pop")));
    m_logo_glow_slider->setValue(static_cast<int>(std::round(m_recipe.value("logo_glow").toDouble(0.60) * 100)));
    m_logo_sheen_slider->setValue(static_cast<int>(std::round(m_recipe.value("logo_sheen").toDouble(0.65) * 100)));

    m_sfx_combo->setCurrentIndex(index_from_sfx_id(m_recipe.value("sfx_kind").toString("air_whoosh")));
    m_wav_edit->setText(m_recipe.value("sfx_custom_wav_path").toString());
    m_sfx_vol_slider->setValue(static_cast<int>(std::round(m_recipe.value("sfx_volume_db").toDouble(-6))));
    m_sfx_pitch_slider->setValue(static_cast<int>(std::round(m_recipe.value("sfx_pitch").toDouble(1.0) * 100)));
    m_audio_fade_combo->setCurrentIndex(index_from_fade_id(m_recipe.value("audio_fade_mode").toString("crossfade")));
    m_duration_spin->setValue(m_recipe.value("recommended_duration_ms").toInt(1400));

    m_hold_val->setText(QString("%1 ms").arg(m_hold_slider->value()));
    m_angle_val->setText(QString("%1°").arg(m_angle_slider->value()));
    m_softness_val->setText(QString("%1%").arg(m_softness_slider->value()));
    m_cut_val->setText(QString("%1%").arg(m_cut_slider->value()));
    m_glitch_val->setText(QString("%1%").arg(m_glitch_slider->value()));
    m_vhs_val->setText(QString("%1%").arg(m_vhs_slider->value()));
    m_chroma_val->setText(QString("%1%").arg(m_chroma_slider->value()));
    m_grunge_val->setText(QString("%1%").arg(m_grunge_slider->value()));
    m_glow_val->setText(QString("%1%").arg(m_glow_slider->value()));
    m_anamorphic_val->setText(QString("%1%").arg(m_anamorphic_slider->value()));
    m_halftone_val->setText(QString("%1%").arg(m_halftone_slider->value()));
    m_particles_val->setText(QString("%1%").arg(m_particles_slider->value()));
    m_logo_scale_val->setText(QString("%1%").arg(m_logo_scale_slider->value()));
    m_logo_glow_val->setText(QString("%1%").arg(m_logo_glow_slider->value()));
    m_logo_sheen_val->setText(QString("%1%").arg(m_logo_sheen_slider->value()));
    m_sfx_vol_val->setText(QString("%1 dB").arg(m_sfx_vol_slider->value()));
    m_sfx_pitch_val->setText(QString("%1×").arg(m_sfx_pitch_slider->value() / 100.0, 0, 'f', 2));
    m_updating_ui = false;
}

void StingerStudioDialog::on_recipe_edited(bool rebuild_brand)
{
    if (m_updating_ui)
        return;
    m_hold_val->setText(QString("%1 ms").arg(m_hold_slider->value()));
    m_angle_val->setText(QString("%1°").arg(m_angle_slider->value()));
    m_softness_val->setText(QString("%1%").arg(m_softness_slider->value()));
    m_cut_val->setText(QString("%1%").arg(m_cut_slider->value()));
    m_glitch_val->setText(QString("%1%").arg(m_glitch_slider->value()));
    m_vhs_val->setText(QString("%1%").arg(m_vhs_slider->value()));
    m_chroma_val->setText(QString("%1%").arg(m_chroma_slider->value()));
    m_grunge_val->setText(QString("%1%").arg(m_grunge_slider->value()));
    m_glow_val->setText(QString("%1%").arg(m_glow_slider->value()));
    m_anamorphic_val->setText(QString("%1%").arg(m_anamorphic_slider->value()));
    m_halftone_val->setText(QString("%1%").arg(m_halftone_slider->value()));
    m_particles_val->setText(QString("%1%").arg(m_particles_slider->value()));
    m_logo_scale_val->setText(QString("%1%").arg(m_logo_scale_slider->value()));
    m_logo_glow_val->setText(QString("%1%").arg(m_logo_glow_slider->value()));
    m_logo_sheen_val->setText(QString("%1%").arg(m_logo_sheen_slider->value()));
    m_sfx_vol_val->setText(QString("%1 dB").arg(m_sfx_vol_slider->value()));
    m_sfx_pitch_val->setText(QString("%1×").arg(m_sfx_pitch_slider->value() / 100.0, 0, 'f', 2));

    m_recipe = current_recipe_object();
    if (rebuild_brand) {
        m_brand_image = stinger_build_brand_image(m_logo_edit->text(), m_tagline_edit->text());
    }
    render_preview_now();
}

void StingerStudioDialog::render_preview_now()
{
    std::string json = current_recipe_json();
    const uint8_t *bptr = nullptr;
    uint32_t bw = 0;
    uint32_t bh = 0;
    if (!m_brand_image.isNull()) {
        bptr = m_brand_image.constBits();
        bw = static_cast<uint32_t>(m_brand_image.width());
        bh = static_cast<uint32_t>(m_brand_image.height());
    }

    stinger_render_preview_rgba(json.c_str(), m_t, kPreviewW, kPreviewH, bptr, bw, bh,
                                m_preview_rgba.data());
    QImage img(m_preview_rgba.data(), kPreviewW, kPreviewH, kPreviewW * 4, QImage::Format_RGBA8888);

    StingerFrameUniforms uf{};
    stinger_compute_uniforms(json.c_str(), m_t, static_cast<uint32_t>(m_duration_spin->value()),
                             &uf);
    m_preview->set_frame(img.copy(), m_t, uf.cut_point, uf.hold_start, uf.hold_end);

    const int ms = static_cast<int>(std::round(m_t * m_duration_spin->value()));
    m_time_label->setText(
        QString("%1% · %2 ms").arg(static_cast<int>(std::round(m_t * 100.0f))).arg(ms));
}

void StingerStudioDialog::update_color_button(QPushButton *btn, const QString &hex)
{
    QColor c(hex);
    if (!c.isValid())
        c = QColor("#3CA0FF");
    const int luma = (c.red() * 299 + c.green() * 587 + c.blue() * 114) / 1000;
    const QString fg = luma > 140 ? "#06121F" : "#ECEDEF";
    btn->setText(c.name().toUpper());
    btn->setStyleSheet(QString("background: %1; color: %2; border: 1px solid rgba(255,255,255,0.22); "
                               "border-radius: 7px; padding: 6px 12px; font-weight: 700; "
                               "font-family: \"Cascadia Mono\", Consolas, monospace;")
                           .arg(c.name(), fg));
}

void StingerStudioDialog::pick_color(QString &target, QPushButton *btn)
{
    QColor chosen = QColorDialog::getColor(QColor(target), this, "Choose Color");
    if (!chosen.isValid())
        return;
    target = chosen.name().toUpper();
    update_color_button(btn, target);
    on_recipe_edited(false);
}

void StingerStudioDialog::preview_sfx()
{
    stop_sfx();
    std::string json = current_recipe_json();
    size_t len = 0;
    uint8_t *wav = stinger_synthesize_sfx_wav(json.c_str(),
                                              static_cast<uint32_t>(m_duration_spin->value()), &len);
    if (!wav || len == 0)
        return;
    m_sfx_wav_buf.assign(wav, wav + len);
    stinger_free_bytes(wav, len);
#ifdef _WIN32
    PlaySoundW(reinterpret_cast<LPCWSTR>(m_sfx_wav_buf.data()), nullptr,
               SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#endif
}

void StingerStudioDialog::stop_sfx()
{
#ifdef _WIN32
    PlaySoundW(nullptr, nullptr, 0);
#endif
}

void StingerStudioDialog::apply_to_selected_transition()
{
    const int idx = m_transition_combo->currentIndex();
    if (idx < 0 || idx >= m_transition_names.size()) {
        QMessageBox::information(
            this, "No Stinger Studio Transition",
            "Add a transition first in OBS via Scene Transitions → '+' → Stinger Studio, "
            "then click Refresh and Apply to OBS.");
        return;
    }
    obs_source_t *src = find_transition_by_name(m_transition_names[idx]);
    if (!src) {
        QMessageBox::warning(this, "Transition Missing", "The selected transition could not be found.");
        return;
    }
    stinger_apply_recipe_to_source(src, current_recipe_json());
    if (m_sync_duration_cb->isChecked()) {
        obs_source_t *current = obs_frontend_get_current_transition();
        if (current == src) {
            obs_frontend_set_transition_duration(m_duration_spin->value());
        }
        if (current)
            obs_source_release(current);
    }
    obs_source_release(src);
    m_status_badge->setText("Applied!");
}

void StingerStudioDialog::import_preset_json()
{
    const QString path = QFileDialog::getOpenFileName(
        this, "Import Stinger Preset", QString(), "Stinger Preset (*.json)");
    if (path.isEmpty())
        return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "Import Failed", "Could not read the selected file.");
        return;
    }
    QJsonParseError err{};
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        QMessageBox::warning(this, "Import Failed", "Selected file is not valid JSON preset data.");
        return;
    }
    load_recipe_object(doc.object(), true);
}

void StingerStudioDialog::export_preset_json()
{
    const QString path = QFileDialog::getSaveFileName(
        this, "Export Stinger Preset", "my-stinger.json", "Stinger Preset (*.json)");
    if (path.isEmpty())
        return;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, "Export Failed", "Could not write preset file.");
        return;
    }
    std::string json = current_recipe_json();
    f.write(json.data(), static_cast<qint64>(json.size()));
    f.close();
}

void StingerStudioDialog::reset_to_default()
{
    std::string def = take_cstr(stinger_default_recipe_json());
    QJsonObject obj = QJsonDocument::fromJson(QByteArray::fromStdString(def)).object();
    load_recipe_object(obj, true);
}
