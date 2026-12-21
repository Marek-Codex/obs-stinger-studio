#include "StingerStudioDialog.h"
#include "StingerTransition.h"
#include "StudioWidgets.h"
#include "stinger_ffi.h"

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

#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QFile>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QShortcut>
#include <QSpinBox>
#include <QStyle>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace {

struct StyleInfo {
    const char *id;
    const char *name;
    const char *angle;  // label for the angle control, or null when the style ignores it
    const char *layers; // label for the layers control, or null
    bool softness;
    const char *sfx; // sound that suits it, for Surprise me
    float still;     // how far into the In phase its thumbnail looks best
};

// Order matches TransitionStyle in stinger-core.
const StyleInfo kStyles[] = {
    {"ribbon_slash", "Ribbon Slash", "Slash angle", "Ribbons", true, "air_whoosh", 0.36f},
    {"blast_doors", "Blast Doors", "Door angle", "Door plates", true, "shutter_clack", 0.26f},
    {"kinetic_chevrons", "Chevrons", "Direction", "Arrows", true, "air_whoosh", 0.36f},
    {"cyber_tear", "Cyber Tear", nullptr, "Block detail", false, "cyber_zap", 0.38f},
    {"liquid_wave", "Liquid Wave", "Flow direction", "Waves", true, "soft_swish", 0.42f},
    {"geometric_iris", "Iris", "Rotation", "Blade detail", true, "sub_impact", 0.32f},
    {"venetian_slats", "Slats", "Slat angle", "Slats", false, "shutter_clack", 0.42f},
    {"whip_pan", "Whip Pan", "Pan direction", "Light streaks", false, "vhs_static", 0.70f},
    {"pixel_mosaic", "Mosaic", "Wave direction", "Tile density", false, "crt_zap", 0.32f},
    {"grunge_matte", "Dry Brush", "Stroke angle", "Strokes", true, "grunge_rumble", 0.45f},
    {"shatter_glass", "Shatter", nullptr, "Shard count", false, "glass_shatter", 0.72f},
    {"crt_power_off", "CRT Off", nullptr, nullptr, false, "crt_zap", 0.42f},
    {"ink_bloom", "Ink Bloom", nullptr, "Ink drops", true, "soft_swish", 0.62f},
    {"radial_radar", "Radar", "Start angle", "Contacts", true, "sub_impact", 0.45f},
};
static_assert(std::size(kStyles) == StingerRenderer::kStyles, "style table out of date");

int style_index(const QString &id)
{
    for (int i = 0; i < StingerRenderer::kStyles; i++) {
        if (id == kStyles[i].id)
            return i;
    }
    return 0;
}

struct Palette {
    const char *name, *primary, *secondary, *accent;
};
const Palette kPalettes[] = {
    {"Smoke", "#0B0C0E", "#17181C", "#3CA0FF"},  {"Crimson", "#0E0A0C", "#5E0A17", "#FF3350"},
    {"Violet", "#0A0912", "#1E1233", "#A03CFF"}, {"Amber", "#0E0C0A", "#2A1D10", "#F0B35A"},
    {"Mint", "#08100E", "#12302A", "#34D399"},   {"Sunset", "#140B1C", "#4A1648", "#FF7A45"},
    {"Ice", "#0A1016", "#1C3A52", "#9BE8FF"},    {"Toxic", "#0A0E08", "#1C2C12", "#B6FF3C"},
    {"Rose", "#120A10", "#3C1230", "#FF6FB5"},   {"Mono", "#08090A", "#24272C", "#F2F4F8"},
};

std::string take_string(char *ptr)
{
    if (!ptr)
        return "{}";
    std::string out(ptr);
    stinger_free_string(ptr);
    return out;
}

QJsonObject parse(const std::string &json)
{
    return QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
}

std::string serialize(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

int duration_of(const QJsonObject &recipe) { return recipe.value("recommended_duration_ms").toInt(1400); }

// Owned reference to an OBS source, released on scope exit.
struct SourceRef {
    obs_source_t *ptr = nullptr;
    explicit SourceRef(obs_source_t *p) : ptr(p) {}
    SourceRef(SourceRef &&o) noexcept : ptr(o.ptr) { o.ptr = nullptr; }
    SourceRef(const SourceRef &) = delete;
    SourceRef &operator=(const SourceRef &) = delete;
    ~SourceRef()
    {
        if (ptr)
            obs_source_release(ptr);
    }
};

template<typename Fn> void for_each_stinger(Fn fn)
{
    struct obs_frontend_source_list list{};
    obs_frontend_get_transitions(&list);
    for (size_t i = 0; i < list.sources.num; i++) {
        obs_source_t *src = list.sources.array[i];
        const char *id = src ? obs_source_get_id(src) : nullptr;
        const char *name = src ? obs_source_get_name(src) : nullptr;
        if (id && name && strcmp(id, STINGER_SOURCE_ID) == 0)
            fn(src, QString::fromUtf8(name));
    }
    obs_frontend_source_list_free(&list);
}

SourceRef find_stinger(const QString &wanted)
{
    obs_source_t *found = nullptr;
    for_each_stinger([&](obs_source_t *src, const QString &name) {
        if (!found && name == wanted)
            found = obs_source_get_ref(src);
    });
    return SourceRef(found);
}

// Stand-in emblem so logo controls have something to act on before the user adds artwork.
QImage sample_logo()
{
    QImage img(900, 420, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    QLinearGradient face(0, 0, 0, 420);
    face.setColorAt(0.0, QColor("#FFFFFF"));
    face.setColorAt(1.0, QColor("#C9D0DB"));
    p.setPen(QPen(QBrush(face), 14, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawRoundedRect(QRectF(30, 30, 840, 360), 46, 46);
    QFont f("Segoe UI Variable Display");
    f.setPixelSize(130);
    f.setWeight(QFont::Black);
    p.setFont(f);
    p.drawText(img.rect(), Qt::AlignCenter, "YOUR LOGO");
    p.end();
    return img.convertToFormat(QImage::Format_RGBA8888);
}

QPushButton *make_button(const QString &text, const char *name = nullptr)
{
    auto *b = new QPushButton(text);
    b->setAutoDefault(false);
    b->setFocusPolicy(Qt::TabFocus); // keep Space free for play/pause after a click
    if (name)
        b->setObjectName(name);
    return b;
}

QLabel *make_label(const QString &text, const char *name)
{
    auto *l = new QLabel(text);
    l->setObjectName(name);
    return l;
}

QWidget *labelled_row(const QString &label, QWidget *content)
{
    auto *row = new QWidget();
    auto *lay = new QHBoxLayout(row);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(10);
    auto *l = make_label(label, "RowLabel");
    l->setFixedWidth(118);
    lay->addWidget(l);
    lay->addWidget(content, 1);
    return row;
}

struct Page {
    QScrollArea *area;
    QVBoxLayout *lay;
};

Page make_page()
{
    auto *area = new QScrollArea();
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setFrameShape(QFrame::NoFrame);
    auto *body = new QWidget();
    body->setObjectName("PageBody");
    auto *lay = new QVBoxLayout(body);
    lay->setContentsMargins(14, 14, 14, 14);
    lay->setSpacing(10);
    area->setWidget(body);
    return {area, lay};
}

void add_heading(QVBoxLayout *page, const QString &text)
{
    if (page->count() > 0)
        page->addSpacing(8);
    page->addWidget(make_label(text, "Heading"));
}

} // namespace

StingerStudioDialog::StingerStudioDialog(const std::string &effect_path, QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Stinger Studio");
    setWindowFlags(windowFlags() | Qt::WindowMinMaxButtonsHint);
    setMinimumSize(1020, 640);
    resize(1320, 800);

    m_engine = std::make_unique<StingerPreviewEngine>(effect_path);
    m_tile_engine = std::make_unique<StingerPreviewEngine>(effect_path);
    m_defaults = parse(take_string(stinger_default_recipe_json()));
    m_recipe = m_defaults;

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 12);
    root->setSpacing(12);
    root->addWidget(build_top_bar());

    auto *body = new QHBoxLayout();
    body->setSpacing(16);
    body->addWidget(build_stage(), 1);
    m_tabs = new QTabWidget();
    m_tabs->setFixedWidth(440);
    m_tabs->addTab(build_presets_page(), "Presets");
    m_tabs->addTab(build_style_page(), "Style");
    m_tabs->addTab(build_effects_page(), "Effects");
    m_tabs->addTab(build_brand_page(), "Brand");
    m_tabs->addTab(build_sound_page(), "Sound");
    body->addWidget(m_tabs);
    root->addLayout(body, 1);
    root->addWidget(build_footer());
    apply_theme();

    auto *undo = new QShortcut(QKeySequence::Undo, this);
    connect(undo, &QShortcut::activated, m_undo_btn, &QPushButton::click);
    auto *redo = new QShortcut(QKeySequence::Redo, this);
    connect(redo, &QShortcut::activated, m_redo_btn, &QPushButton::click);

    // Work that is too heavy for every slider step runs once the user pauses.
    m_settle_timer.setSingleShot(true);
    m_settle_timer.setInterval(180);
    connect(&m_settle_timer, &QTimer::timeout, this, [this]() {
        refresh_waveform();
        for (auto &tile : m_tiles)
            tile.stale |= tile.preset.isEmpty();
    });
    m_timer.setInterval(16);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &StingerStudioDialog::tick);
    m_tile_timer.setInterval(33);
    connect(&m_tile_timer, &QTimer::timeout, this, &StingerStudioDialog::tick_tiles);

    obs_frontend_add_event_callback(on_frontend_event, this);
    rebuild_brand();
    recipe_changed(true);
    refresh_scenes();
    set_status("", "info");
    m_clock.start();
    m_preview->setFocus();
}

StingerStudioDialog::~StingerStudioDialog()
{
    obs_frontend_remove_event_callback(on_frontend_event, this);
    stop_sfx();
}

// ------------------------------------------------------------------ layout

QWidget *StingerStudioDialog::build_top_bar()
{
    auto *bar = new QWidget();
    auto *lay = new QHBoxLayout(bar);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(8);
    lay->addWidget(make_label("Stinger Studio", "Title"));
    lay->addSpacing(12);
    lay->addWidget(make_label("Editing", "Muted"));
    m_transition_combo = new StudioCombo();
    m_transition_combo->setMinimumWidth(230);
    m_transition_combo->setAccessibleName("OBS transition to edit");
    connect(m_transition_combo, &QComboBox::activated, this, [this](int index) {
        if (index == m_transition_index || index >= m_transition_names.size())
            return;
        if (!resolve_unsaved()) {
            m_transition_combo->setCurrentIndex(m_transition_index);
            return;
        }
        m_transition_index = index;
        load_selected_transition();
    });
    lay->addWidget(m_transition_combo);
    m_status = make_label("", "Status");
    lay->addWidget(m_status);
    lay->addStretch(1);
    m_undo_btn = make_button("Undo");
    m_undo_btn->setToolTip("Undo the last change (Ctrl+Z)");
    connect(m_undo_btn, &QPushButton::clicked, this, [this]() { step_history(m_undo, m_redo); });
    lay->addWidget(m_undo_btn);
    m_redo_btn = make_button("Redo");
    m_redo_btn->setToolTip("Redo (Ctrl+Y)");
    connect(m_redo_btn, &QPushButton::clicked, this, [this]() { step_history(m_redo, m_undo); });
    lay->addWidget(m_redo_btn);
    return bar;
}

QWidget *StingerStudioDialog::build_stage()
{
    auto *stage = new QWidget();
    auto *lay = new QVBoxLayout(stage);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(10);

    m_preview = new StudioPreview();
    connect(m_preview, &StudioPreview::clicked, this, [this]() { set_playing(!m_playing); });
    lay->addWidget(m_preview, 1);

    m_timeline = new StudioTimeline();
    connect(m_timeline, &StudioTimeline::scrubbed, this, &StingerStudioDialog::pause_at);
    connect(m_timeline, &StudioTimeline::cut_changed, this,
            [this](float cut) { edit("cut_point", std::round(cut * 100.0) / 100.0, true); });
    connect(m_timeline, &StudioTimeline::hold_changed, this, [this](int ms) { edit("hold_ms", ms, true); });
    lay->addWidget(m_timeline);

    auto *transport = new QHBoxLayout();
    transport->setSpacing(8);
    m_play_btn = make_button("Pause");
    m_play_btn->setFixedWidth(82);
    m_play_btn->setToolTip("Play or pause (Space)");
    connect(m_play_btn, &QPushButton::clicked, this, [this]() { set_playing(!m_playing); });
    transport->addWidget(m_play_btn);

    auto *speeds = new QButtonGroup(this);
    auto *speed_lay = new QHBoxLayout();
    speed_lay->setSpacing(2);
    const QPair<const char *, double> speed_options[] = {{"¼×", 0.25}, {"½×", 0.5}, {"1×", 1.0}};
    for (const auto &option : speed_options) {
        const double value = option.second;
        auto *b = make_button(QString::fromUtf8(option.first), "Segment");
        b->setCheckable(true);
        b->setChecked(value == 1.0);
        b->setToolTip(QString("Preview at %1% speed").arg(static_cast<int>(value * 100)));
        connect(b, &QPushButton::clicked, this, [this, value]() {
            m_speed = value;
            if (value != 1.0)
                stop_sfx();
        });
        speeds->addButton(b);
        speed_lay->addWidget(b);
    }
    transport->addLayout(speed_lay);

    m_loop = new StudioCheck("Loop");
    m_loop->setChecked(true);
    transport->addWidget(m_loop);
    m_sound = new StudioCheck("Sound");
    m_sound->setToolTip("Play the sound effect with the preview at 1× speed.\n"
                        "It uses your default Windows audio device, so viewers can hear it "
                        "if OBS is capturing desktop audio.");
    connect(m_sound, &QCheckBox::toggled, this, [this](bool on) {
        if (on)
            restart();
        else
            stop_sfx();
    });
    transport->addWidget(m_sound);
    transport->addStretch(1);
    m_time_label = make_label("", "Mono");
    m_time_label->setMinimumWidth(110);
    m_time_label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    transport->addWidget(m_time_label);
    lay->addLayout(transport);

    auto *scenes = new QHBoxLayout();
    scenes->setSpacing(8);
    scenes->addWidget(make_label("Preview from", "Muted"));
    m_scene_a = new StudioCombo();
    m_scene_a->setAccessibleName("Preview from scene");
    m_scene_b = new StudioCombo();
    m_scene_b->setAccessibleName("Preview to scene");
    scenes->addWidget(m_scene_a, 1);
    scenes->addWidget(make_label("to", "Muted"));
    scenes->addWidget(m_scene_b, 1);
    for (auto *combo : {m_scene_a, m_scene_b}) {
        combo->setToolTip("Which picture the preview uses. This never switches scenes in OBS.");
        connect(combo, &QComboBox::activated, this, [this](int) { apply_preview_scenes(); });
    }
    scenes->addSpacing(12);
    scenes->addWidget(make_label("Duration", "Muted"));
    m_duration = new QSpinBox();
    m_duration->setRange(300, 3000);
    m_duration->setSingleStep(50);
    m_duration->setSuffix(" ms");
    m_duration->setKeyboardTracking(false);
    m_duration->setAccessibleName("Duration");
    connect(m_duration, &QSpinBox::valueChanged, this, [this](int v) { edit("recommended_duration_ms", v); });
    m_sync.push_back([this]() { m_duration->setValue(duration_of(m_recipe)); });
    scenes->addWidget(m_duration);
    lay->addLayout(scenes);
    return stage;
}

void StingerStudioDialog::add_tile(StudioTile *tile, const QJsonObject &preset, const QString &style)
{
    const int index = static_cast<int>(m_tiles.size());
    m_tiles.push_back({tile, preset, style, true});
    connect(tile, &StudioTile::hover_changed, this, [this, index](bool inside) {
        if (inside)
            m_hover = index;
        else if (m_hover == index)
            m_hover = -1;
        m_tiles[index].stale = true; // back to its still once the pointer leaves
        m_hover_primed = false;
        m_hover_clock.start();
    });
}

QWidget *StingerStudioDialog::build_presets_page()
{
    const Page page = make_page();
    auto *actions = new QHBoxLayout();
    auto *surprise = make_button("Surprise me", "Accent");
    surprise->setToolTip("Roll a new style, palette and effects. Your logo and tagline stay.");
    connect(surprise, &QPushButton::clicked, this, &StingerStudioDialog::randomize);
    actions->addWidget(surprise, 1);
    auto *import_btn = make_button("Import…");
    connect(import_btn, &QPushButton::clicked, this, &StingerStudioDialog::import_recipe);
    actions->addWidget(import_btn);
    auto *export_btn = make_button("Export…");
    connect(export_btn, &QPushButton::clicked, this, &StingerStudioDialog::export_recipe);
    actions->addWidget(export_btn);
    page.lay->addLayout(actions);

    auto *grid = new QGridLayout();
    grid->setSpacing(10);
    const QJsonArray presets =
        QJsonDocument::fromJson(QByteArray::fromStdString(take_string(stinger_presets_json()))).array();
    for (int i = 0; i < presets.size(); i++) {
        const QJsonObject preset = presets[i].toObject();
        auto *tile = new StudioTile(preset.value("name").toString(), true);
        tile->setToolTip(preset.value("description").toString());
        const QString id = preset.value("id").toString();
        connect(tile, &QAbstractButton::clicked, this, [this, id]() { load_preset(id); });
        add_tile(tile, preset, preset.value("recipe").toObject().value("style").toString());
        grid->addWidget(tile, i / 2, i % 2);
    }
    page.lay->addLayout(grid);
    page.lay->addStretch(1);
    return page.area;
}

QWidget *StingerStudioDialog::build_style_page()
{
    const Page page = make_page();
    auto *grid = new QGridLayout();
    grid->setSpacing(6);
    for (int i = 0; i < StingerRenderer::kStyles; i++) {
        const QString id = kStyles[i].id;
        auto *tile = new StudioTile(kStyles[i].name, false);
        connect(tile, &QAbstractButton::clicked, this, [this, id]() {
            edit("style", id);
            recipe_changed(true); // also restores the check mark when the current style is clicked again
            restart();
        });
        add_tile(tile, {}, id);
        grid->addWidget(tile, i / 4, i % 4);
        m_sync.push_back([this, tile, id]() { tile->setChecked(m_recipe.value("style").toString() == id); });
    }
    page.lay->addLayout(grid);

    QLabel *shape = make_label("Shape", "Heading");
    page.lay->addSpacing(8);
    page.lay->addWidget(shape);
    m_angle_row = add_slider(page.lay, "angle_deg", "Angle", "", 0, 360, 1.0, [](int v) { return QString("%1°").arg(v); });
    m_layers_row = add_slider(page.lay, "layers", "Layers", "", 1, 5, 1.0, [](int v) { return QString::number(v); });
    m_softness_row = add_percent(page.lay, "softness", "Edge softness", "From razor sharp to feathered.");
    m_iris_row = add_choice(page.lay, "iris_sides", "Opening", {"0", "3", "4", "6", "8"},
                            {"Circle", "Triangle", "Diamond", "Hexagon", "Octagon"});
    // Only show what the chosen style reacts to, worded for that style.
    m_sync.push_back([this, shape]() {
        const StyleInfo &s = kStyles[style_index(m_recipe.value("style").toString())];
        auto show = [](QWidget *row, const char *label) {
            row->setVisible(label != nullptr);
            if (label)
                row->findChild<QLabel *>("RowLabel")->setText(label);
        };
        show(m_angle_row, s.angle);
        show(m_layers_row, s.layers);
        m_softness_row->setVisible(s.softness);
        m_iris_row->setVisible(!strcmp(s.id, "geometric_iris"));
        shape->setVisible(s.angle || s.layers || s.softness);
    });

    add_heading(page.lay, "Timing");
    add_choice(page.lay, "easing", "Movement", {"snappy_expo", "back_overshoot", "smooth_cubic", "elastic", "linear"},
               {"Snappy", "Overshoot", "Smooth", "Elastic", "Constant speed"});
    add_slider(page.lay, "hold_ms", "Logo hold",
               "How long the screen stays covered. You can also drag the blue edges on the timeline.", 0, 1000, 1.0,
               [](int v) { return QString("%1 ms").arg(v); });
    add_slider(page.lay, "cut_point", "Cut point",
               "When OBS swaps the scenes behind the cover. You can also drag the amber marker on the timeline.", 25, 75,
               0.01, [](int v) { return QString("%1%").arg(v); });
    page.lay->addStretch(1);
    return page.area;
}

QWidget *StingerStudioDialog::build_effects_page()
{
    const Page page = make_page();
    add_heading(page.lay, "Motion");
    add_percent(page.lay, "fx_motion_blur", "Motion blur", "Shutter blur on everything that moves.");
    add_percent(page.lay, "fx_camera", "Camera punch", "Push-in and impact shake when the cover lands.");
    add_heading(page.lay, "Light");
    add_percent(page.lay, "fx_glow", "Glow", "How brightly edges burn and bloom.");
    add_percent(page.lay, "fx_anamorphic", "Lens streaks", "Horizontal flares from bright highlights.");
    add_percent(page.lay, "fx_particles", "Sparks and dust", "Sparks from the impact and dust in the air.");
    add_heading(page.lay, "Lens and tape");
    add_percent(page.lay, "fx_chromatic", "Colour fringing", "Lens dispersion towards the corners.");
    add_percent(page.lay, "fx_grunge", "Film grain", "Grain, scratches and wear.");
    add_percent(page.lay, "fx_halftone", "Halftone", "Printed dot pattern in the panels.");
    add_percent(page.lay, "fx_glitch", "Glitch", "Bursts of displaced blocks.");
    add_percent(page.lay, "fx_vhs", "VHS", "Tracking errors, wobble, scanlines and chroma bleed.");
    page.lay->addSpacing(6);
    auto *off = make_button("Turn all effects off");
    connect(off, &QPushButton::clicked, this, [this]() {
        QJsonObject r = m_recipe;
        for (const QString &key : m_recipe.keys()) {
            if (key.startsWith("fx_"))
                r[key] = 0.0;
        }
        replace_recipe(r, true);
    });
    page.lay->addWidget(off, 0, Qt::AlignLeft);
    page.lay->addWidget(make_label("Double-click any slider to reset it.", "Muted"));
    page.lay->addStretch(1);
    return page.area;
}

QWidget *StingerStudioDialog::build_brand_page()
{
    const Page page = make_page();
    add_heading(page.lay, "Colours");
    auto *swatches = new QGridLayout();
    swatches->setSpacing(6);
    int n = 0;
    for (const Palette &pal : kPalettes) {
        auto *chip = new StudioSwatch(pal.name, QColor(pal.primary), QColor(pal.secondary), QColor(pal.accent));
        connect(chip, &QAbstractButton::clicked, this, [this, pal]() {
            QJsonObject r = m_recipe;
            r["primary_color"] = pal.primary;
            r["secondary_color"] = pal.secondary;
            r["accent_color"] = pal.accent;
            replace_recipe(r, true);
        });
        swatches->addWidget(chip, n / 5, n % 5);
        n++;
    }
    page.lay->addLayout(swatches);
    auto *colors = new QHBoxLayout();
    colors->setSpacing(8);
    colors->addWidget(add_color("primary_color", "Base"), 1);
    colors->addWidget(add_color("secondary_color", "Panels"), 1);
    colors->addWidget(add_color("accent_color", "Accent"), 1);
    page.lay->addLayout(colors);

    add_heading(page.lay, "Logo");
    auto *file_row = new QWidget();
    auto *file_lay = new QHBoxLayout(file_row);
    file_lay->setContentsMargins(0, 0, 0, 0);
    file_lay->setSpacing(6);
    m_logo_edit = new QLineEdit();
    m_logo_edit->setPlaceholderText("No image");
    m_logo_edit->setAccessibleName("Logo image file");
    connect(m_logo_edit, &QLineEdit::editingFinished, this,
            [this]() { edit("logo_path", m_logo_edit->text().trimmed()); });
    m_sync.push_back([this]() { m_logo_edit->setText(m_recipe.value("logo_path").toString()); });
    file_lay->addWidget(m_logo_edit, 1);
    auto *browse = make_button("Browse…");
    browse->setToolTip("PNG with a transparent background works best.");
    connect(browse, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(this, "Choose a logo", m_recipe.value("logo_path").toString(),
                                                          "Images (*.png *.webp *.jpg *.jpeg *.bmp)");
        if (path.isEmpty())
            return;
        edit("logo_path", path, true);
        restart();
    });
    file_lay->addWidget(browse);
    auto *clear = make_button("Clear");
    connect(clear, &QPushButton::clicked, this, [this]() { edit("logo_path", QString(), true); });
    file_lay->addWidget(clear);
    page.lay->addWidget(labelled_row("Image", file_row));
    m_logo_error = make_label("This image can't be opened. Check that the file is still there.", "Error");
    m_logo_error->setWordWrap(true);
    page.lay->addWidget(m_logo_error);

    auto *tagline = new QLineEdit();
    tagline->setMaxLength(80);
    tagline->setPlaceholderText("LIVE NOW");
    tagline->setAccessibleName("Tagline");
    connect(tagline, &QLineEdit::textEdited, this, [this](const QString &text) { edit("tagline", text); });
    m_sync.push_back([this, tagline]() {
        if (tagline->text() != m_recipe.value("tagline").toString())
            tagline->setText(m_recipe.value("tagline").toString());
    });
    page.lay->addWidget(labelled_row("Tagline", tagline));
    auto *font_row = new QWidget();
    auto *font_lay = new QHBoxLayout(font_row);
    font_lay->setContentsMargins(0, 0, 0, 0);
    font_lay->setSpacing(6);
    m_font_btn = make_button("Default (Segoe UI)");
    m_font_btn->setAccessibleName("Tagline font");
    m_font_btn->setToolTip("Browse 1,900+ live Google Fonts, installed Windows fonts, or local .ttf/.otf files.");
    connect(m_font_btn, &QPushButton::clicked, this, &StingerStudioDialog::choose_tagline_font);
    m_sync.push_back([this]() {
        const QString fam = m_recipe.value("tagline_font").toString().trimmed();
        const QString src = m_recipe.value("tagline_font_source").toString("system");
        if (fam.isEmpty()) {
            m_font_btn->setText("Default (Segoe UI)");
        } else if (src == "google") {
            m_font_btn->setText(fam + "  · Google");
        } else if (src == "file") {
            m_font_btn->setText(fam + "  · File");
        } else {
            m_font_btn->setText(fam);
        }
    });
    font_lay->addWidget(m_font_btn, 1);
    auto *font_reset = make_button("Reset");
    connect(font_reset, &QPushButton::clicked, this, [this]() {
        QJsonObject r = m_recipe;
        r["tagline_font"] = "";
        r["tagline_font_source"] = "system";
        r["tagline_font_path"] = "";
        replace_recipe(r, true);
    });
    font_lay->addWidget(font_reset);
    page.lay->addWidget(labelled_row("Font", font_row));

    add_choice(page.lay, "tagline_style", "Text style",
               {"chrome", "solid_white", "accent", "accent_gradient", "custom"},
               {"Chrome", "Solid white", "Accent", "Accent gradient", "Custom colour"});
    m_tagline_color_row = labelled_row("Text colour", add_color("tagline_color", "Tagline"));
    page.lay->addWidget(m_tagline_color_row);
    m_sync.push_back([this]() {
        m_tagline_color_row->setVisible(m_recipe.value("tagline_style").toString("chrome") == "custom");
    });
    add_slider(page.lay, "tagline_spacing", "Letter spacing", "Spacing between tagline characters.", 90, 145, 1.0,
               [](int v) { return QString("%1%").arg(v); });

    m_sample_logo = new StudioCheck("Preview with a sample logo until I add mine");
    m_sample_logo->setToolTip("Only in this window. OBS never shows the sample.");
    m_sample_logo->setChecked(true);
    connect(m_sample_logo, &QCheckBox::toggled, this, [this]() { rebuild_brand(); });
    page.lay->addWidget(m_sample_logo);

    add_heading(page.lay, "Presentation");
    add_choice(page.lay, "logo_anim", "Entrance",
               {"none", "pop", "slide", "spin", "glitch_in", "fade_pulse", "zoom_impact"},
               {"None", "Pop", "Slide up", "Spin", "Glitch in", "Fade and pulse", "Zoom impact"});
    add_choice(page.lay, "brand_frame", "Frame", {"none", "minimal_line", "tech_brackets", "glow_halo", "pulse_ring"},
               {"None", "Drawn lines", "Tech brackets", "Glow halo", "Pulse ring"});
    add_slider(page.lay, "logo_scale", "Size", "", 15, 90, 0.01, [](int v) { return QString("%1%").arg(v); });
    add_percent(page.lay, "logo_glow", "Logo glow", "");
    add_percent(page.lay, "logo_sheen", "Light sweep", "A highlight that runs across the logo during the hold.");
    page.lay->addStretch(1);
    return page.area;
}

QWidget *StingerStudioDialog::build_sound_page()
{
    const Page page = make_page();
    add_heading(page.lay, "Sound effect");
    add_choice(page.lay, "sfx_kind", "Sound",
               {"none", "air_whoosh", "sub_impact", "cyber_zap", "vhs_static", "shutter_clack", "grunge_rumble",
                "soft_swish", "crt_zap", "glass_shatter", "custom_wav"},
               {"None", "Air whoosh", "Sub impact", "Cyber zap", "VHS static", "Shutter clack", "Grunge rumble",
                "Soft swish", "CRT zap", "Glass shatter", "My own WAV file"});
    auto *file_row = new QWidget();
    auto *file_lay = new QHBoxLayout(file_row);
    file_lay->setContentsMargins(0, 0, 0, 0);
    file_lay->setSpacing(6);
    auto *wav = new QLineEdit();
    wav->setAccessibleName("WAV file");
    connect(wav, &QLineEdit::editingFinished, this, [this, wav]() { edit("sfx_custom_wav_path", wav->text().trimmed()); });
    m_sync.push_back([this, wav]() { wav->setText(m_recipe.value("sfx_custom_wav_path").toString()); });
    file_lay->addWidget(wav, 1);
    auto *browse = make_button("Browse…");
    connect(browse, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(this, "Choose a sound", QString(), "WAV audio (*.wav)");
        if (!path.isEmpty())
            edit("sfx_custom_wav_path", path, true);
    });
    file_lay->addWidget(browse);
    m_wav_row = labelled_row("WAV file", file_row);
    page.lay->addWidget(m_wav_row);
    m_sync.push_back([this]() { m_wav_row->setVisible(m_recipe.value("sfx_kind").toString() == "custom_wav"); });
    add_slider(page.lay, "sfx_volume_db", "Volume", "", -30, 0, 1.0, [](int v) { return QString("%1 dB").arg(v); });
    add_slider(page.lay, "sfx_pitch", "Pitch", "", 60, 160, 0.01,
               [](int v) { return QString("%1×").arg(v / 100.0, 0, 'f', 2); });
    auto *listen = make_button("Play sound");
    connect(listen, &QPushButton::clicked, this, &StingerStudioDialog::play_sfx);
    page.lay->addWidget(listen, 0, Qt::AlignLeft);

    add_heading(page.lay, "Scene audio");
    add_choice(page.lay, "audio_fade_mode", "Between scenes", {"crossfade", "fade_out_fade_in", "cut_at_peak"},
               {"Crossfade", "Fade out, then in", "Switch at the cut"});
    page.lay->addStretch(1);
    return page.area;
}

QWidget *StingerStudioDialog::build_footer()
{
    auto *bar = new QWidget();
    auto *lay = new QHBoxLayout(bar);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(8);
    auto *reset = make_button("Start over");
    reset->setToolTip("Back to the default stinger. You can undo this.");
    connect(reset, &QPushButton::clicked, this, [this]() { replace_recipe(m_defaults, true); });
    lay->addWidget(reset);
    lay->addStretch(1);
    m_sync_duration = new StudioCheck("Also set this duration in OBS");
    m_sync_duration->setChecked(true);
    lay->addWidget(m_sync_duration);
    lay->addSpacing(8);
    auto *close_btn = make_button("Close");
    connect(close_btn, &QPushButton::clicked, this, &QWidget::close);
    lay->addWidget(close_btn);
    auto *apply = make_button("Apply to OBS", "Primary");
    connect(apply, &QPushButton::clicked, this, [this]() { apply_to_obs(); });
    lay->addWidget(apply);
    return bar;
}

void StingerStudioDialog::apply_theme()
{
    setStyleSheet(R"(
        QDialog { background: #0B0C0E; }
        QWidget { color: #ECEDEF; font-family: "Segoe UI Variable Text", "Segoe UI", sans-serif; font-size: 13px; }
        QWidget#PageBody, QScrollArea { background: transparent; border: none; }
        QToolTip { background: #1E2024; color: #ECEDEF; border: 1px solid #3A3D44; padding: 5px 7px; }
        QLabel#Title { font-size: 16px; font-weight: 700; }
        QLabel#Heading { font-weight: 700; }
        QLabel#Muted, QLabel#RowLabel, QCheckBox { color: #A4A7AE; }
        QLabel#Mono { color: #A4A7AE; font-family: "Cascadia Mono", Consolas, monospace; font-size: 12px; }
        QLabel#Error { color: #FF8A94; }
        QLabel#Status { padding: 3px 9px; border-radius: 6px; font-size: 12px; font-weight: 600; }
        QLabel#Status[tone="info"] { background: transparent; color: #A4A7AE; }
        QLabel#Status[tone="edit"] { background: rgba(240,179,90,0.15); color: #F0B35A; }
        QLabel#Status[tone="good"] { background: rgba(52,211,153,0.15); color: #4FDDAA; }
        QTabWidget::pane { background: #111215; border: 1px solid rgba(255,255,255,0.07); border-radius: 10px; top: -1px; }
        QTabBar::tab { background: transparent; color: #A4A7AE; padding: 8px 15px; font-weight: 600; border-bottom: 2px solid transparent; }
        QTabBar::tab:selected { color: #ECEDEF; border-bottom: 2px solid #3CA0FF; }
        QTabBar::tab:hover:!selected { color: #ECEDEF; }
        QPushButton { background: #1B1D21; border: 1px solid rgba(255,255,255,0.11); border-radius: 7px; padding: 6px 13px; font-weight: 500; }
        QPushButton:hover { background: #26292F; }
        QPushButton:pressed { background: #15161A; }
        QPushButton:focus { border-color: #3CA0FF; }
        QPushButton:disabled { color: #5C6068; background: #131417; border-color: rgba(255,255,255,0.05); }
        QPushButton#Segment { padding: 6px 9px; border-color: transparent; background: transparent; color: #A4A7AE; }
        QPushButton#Segment:checked { background: #26292F; color: #ECEDEF; }
        QPushButton#Segment:focus { border-color: #3CA0FF; }
        QPushButton#Accent { background: rgba(60,160,255,0.16); border-color: rgba(60,160,255,0.45); color: #A9D5FF; font-weight: 600; }
        QPushButton#Accent:hover { background: rgba(60,160,255,0.26); }
        QPushButton#Primary { background: #3CA0FF; color: #06121F; border: 1px solid #3CA0FF; font-weight: 700; padding: 6px 20px; }
        QPushButton#Primary:hover { background: #66B5FF; }
        QPushButton#Primary:focus { border-color: #FFFFFF; }
        QComboBox, QSpinBox, QLineEdit { background: #1B1D21; border: 1px solid rgba(255,255,255,0.11); border-radius: 7px; padding: 5px 9px; min-height: 18px; selection-background-color: #3CA0FF; selection-color: #06121F; }
        QComboBox:hover, QSpinBox:hover, QLineEdit:hover { background: #212429; }
        QComboBox:focus, QSpinBox:focus, QLineEdit:focus { border-color: #3CA0FF; }
        QComboBox:disabled { color: #A4A7AE; background: #131417; }
        QComboBox::drop-down { border: none; width: 22px; }
        QComboBox QAbstractItemView { background: #1B1D21; border: 1px solid #3A3D44; selection-background-color: #3CA0FF; selection-color: #06121F; }
        QCheckBox { spacing: 7px; }
        QCheckBox:hover { color: #ECEDEF; }
        QCheckBox::indicator { width: 15px; height: 15px; border-radius: 4px; border: 1px solid rgba(255,255,255,0.28); background: #1B1D21; }
        QCheckBox::indicator:checked { background: #3CA0FF; border-color: #3CA0FF; }
        QCheckBox::indicator:focus { border-color: #FFFFFF; }
        QSlider { min-height: 20px; }
        QSlider::groove:horizontal { height: 4px; background: rgba(255,255,255,0.13); border-radius: 2px; }
        QSlider::sub-page:horizontal { background: #3CA0FF; border-radius: 2px; }
        QSlider::handle:horizontal { width: 14px; height: 14px; margin: -5px 0; background: #ECEDEF; border-radius: 7px; }
        QSlider::handle:horizontal:hover, QSlider::handle:horizontal:focus { background: #8CC8FF; }
        QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
        QScrollBar::handle:vertical { background: rgba(255,255,255,0.18); border-radius: 3px; min-height: 30px; }
        QScrollBar::handle:vertical:hover { background: rgba(255,255,255,0.32); }
        QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; height: 0; }
    )");
}

// ------------------------------------------------------------------ bound controls

QWidget *StingerStudioDialog::add_slider(QVBoxLayout *page, const QString &key, const QString &label,
                                         const QString &tip, int lo, int hi, double scale,
                                         const std::function<QString(int)> &text)
{
    auto *slider = new StudioSlider();
    slider->setRange(lo, hi);
    slider->setAccessibleName(label);
    auto *value = make_label("", "Mono");
    value->setFixedWidth(56);
    value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto *content = new QWidget();
    auto *lay = new QHBoxLayout(content);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->addWidget(slider, 1);
    lay->addWidget(value);
    QWidget *row = labelled_row(label, content);
    if (!tip.isEmpty())
        row->setToolTip(tip);
    page->addWidget(row);

    auto position = [scale](const QJsonValue &v) { return static_cast<int>(std::lround(v.toDouble() / scale)); };
    slider->set_default(position(m_defaults.value(key)));
    connect(slider, &QSlider::valueChanged, this, [this, key, scale, value, text](int v) {
        value->setText(text(v));
        edit(key, scale == 1.0 ? QJsonValue(v) : QJsonValue(std::round(v * scale * 100.0) / 100.0));
    });
    m_sync.push_back([this, key, slider, value, text, position]() {
        slider->setValue(position(m_recipe.value(key)));
        value->setText(text(slider->value()));
    });
    return row;
}

QWidget *StingerStudioDialog::add_percent(QVBoxLayout *page, const QString &key, const QString &label,
                                          const QString &tip)
{
    return add_slider(page, key, label, tip, 0, 100, 0.01,
                      [](int v) { return v ? QString("%1%").arg(v) : QString("Off"); });
}

QWidget *StingerStudioDialog::add_choice(QVBoxLayout *page, const QString &key, const QString &label,
                                         const QStringList &ids, const QStringList &names)
{
    auto *combo = new StudioCombo();
    combo->addItems(names);
    combo->setMaxVisibleItems(12);
    combo->setAccessibleName(label);
    QWidget *row = labelled_row(label, combo);
    page->addWidget(row);
    connect(combo, &QComboBox::currentIndexChanged, this, [this, key, ids](int i) {
        if (m_syncing || i < 0)
            return;
        bool number = false;
        const int n = ids[i].toInt(&number);
        edit(key, number ? QJsonValue(n) : QJsonValue(ids[i]), true);
        restart(); // show, or sound, the choice from the top
    });
    m_sync.push_back([this, key, combo, ids]() {
        const QJsonValue v = m_recipe.value(key);
        const auto at = ids.indexOf(v.isString() ? v.toString() : QString::number(v.toInt()));
        combo->setCurrentIndex(std::max(0, static_cast<int>(at)));
    });
    return row;
}

QPushButton *StingerStudioDialog::add_color(const QString &key, const QString &label)
{
    auto *b = make_button(label);
    b->setAccessibleName(label + " colour");
    connect(b, &QPushButton::clicked, this, [this, key]() { pick_color(key); });
    m_sync.push_back([this, b, key, label]() {
        const QColor c(m_recipe.value(key).toString());
        const bool light = c.red() * 0.299 + c.green() * 0.587 + c.blue() * 0.114 > 140;
        b->setText(QString("%1\n%2").arg(label, c.name().toUpper()));
        b->setStyleSheet(QString("QPushButton { background: %1; color: %2; border: 1px solid rgba(255,255,255,0.25); } "
                                 "QPushButton:focus { border-color: #FFFFFF; }")
                             .arg(c.name(), light ? "#0B0C0E" : "#ECEDEF"));
    });
    return b;
}

void StingerStudioDialog::pick_color(const QString &key)
{
    const QJsonObject before = m_recipe;
    const auto undo = m_undo, redo = m_redo;
    const bool dirty = m_dirty;
    QColorDialog dialog(QColor(m_recipe.value(key).toString()), this);
    dialog.setWindowTitle("Choose a colour");
    dialog.setOption(QColorDialog::DontUseNativeDialog); // the native one cannot update live
    connect(&dialog, &QColorDialog::currentColorChanged, this,
            [this, key](const QColor &c) { edit(key, c.name().toUpper(), true); });
    const bool accepted = dialog.exec() == QDialog::Accepted;
    // However many colours were tried, the visit is one undo step, or none if cancelled.
    m_undo = undo;
    m_redo = redo;
    m_last_key.clear();
    if (accepted && m_recipe != before) {
        m_undo.push_back(before);
        m_redo.clear();
    } else {
        m_recipe = before;
        m_dirty = dirty;
        if (!dirty)
            set_status("", "info");
    }
    recipe_changed(true);
}

// ------------------------------------------------------------------ recipe

void StingerStudioDialog::push_undo(const QString &key)
{
    // A drag is one undo step, not a hundred.
    const bool same_gesture = !key.isEmpty() && key == m_last_key && m_last_edit.isValid() && m_last_edit.elapsed() < 800;
    if (!same_gesture) {
        m_undo.push_back(m_recipe);
        if (m_undo.size() > 100)
            m_undo.removeFirst();
    }
    m_redo.clear();
    m_last_key = key;
    m_last_edit.start();
}

void StingerStudioDialog::edit(const QString &key, const QJsonValue &value, bool sync_controls)
{
    if (m_syncing || m_recipe.value(key) == value)
        return;
    push_undo(key);
    m_recipe[key] = value;
    set_dirty(true);
    recipe_changed(sync_controls);
    if (key == "logo_path" || key == "tagline" || key == "tagline_font" ||
        key == "tagline_font_source" || key == "tagline_font_path" || key == "tagline_style" ||
        key == "tagline_color" || key == "tagline_spacing" || key == "accent_color")
        rebuild_brand();
}

void StingerStudioDialog::replace_recipe(const QJsonObject &recipe, bool undoable)
{
    if (undoable) {
        push_undo(QString());
        set_dirty(true);
    }
    m_recipe = parse(take_string(stinger_validate_recipe_json(serialize(recipe).c_str())));
    recipe_changed(true);
    rebuild_brand();
}

void StingerStudioDialog::step_history(QVector<QJsonObject> &from, QVector<QJsonObject> &to)
{
    if (from.isEmpty())
        return;
    to.push_back(m_recipe);
    m_recipe = from.takeLast();
    m_last_key.clear();
    mark_preset(QString());
    set_dirty(true);
    recipe_changed(true);
    rebuild_brand();
}

void StingerStudioDialog::recipe_changed(bool sync_controls)
{
    m_json = take_string(stinger_validate_recipe_json(serialize(m_recipe).c_str()));
    if (sync_controls) {
        m_syncing = true;
        for (const auto &sync : m_sync)
            sync();
        m_syncing = false;
    }
    StingerFrameUniforms u{};
    stinger_compute_uniforms(m_json.c_str(), 0.0f, duration_of(m_recipe), &u);
    m_timeline->set_timing(u.hold_start, u.hold_end, u.cut_point, duration_of(m_recipe));
    m_undo_btn->setEnabled(!m_undo.isEmpty());
    m_redo_btn->setEnabled(!m_redo.isEmpty());
    m_frame_stale = true;
    m_settle_timer.start();
}

void StingerStudioDialog::choose_tagline_font()
{
    StingerFontDialog dlg(m_recipe.value("tagline_font").toString(),
                          m_recipe.value("tagline_font_source").toString("system"),
                          m_recipe.value("tagline_font_path").toString(),
                          m_recipe.value("tagline").toString(), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    QJsonObject r = m_recipe;
    r["tagline_font"] = dlg.selected_family();
    r["tagline_font_source"] = dlg.selected_source();
    r["tagline_font_path"] = dlg.selected_path();
    replace_recipe(r, true);
}

void StingerStudioDialog::rebuild_brand()
{
    const StingerBrandSpec spec = stinger_brand_spec_from_json(m_recipe);
    const QString logo = spec.logo_path.trimmed();
    QImage brand = stinger_build_brand_image(spec);
    m_logo_error->setVisible(!logo.isEmpty() && !QImageReader(logo).canRead());
    m_sample_logo->setVisible(brand.isNull());
    if (brand.isNull() && m_sample_logo->isChecked())
        brand = sample_logo();
    for (auto *engine : {m_engine.get(), m_tile_engine.get()}) {
        if (engine)
            engine->set_brand(brand);
    }
    m_frame_stale = true;

    // Auto-download uncached Google Fonts (e.g. from imported .json recipes) and hot-swap live.
    if (!spec.tagline.trimmed().isEmpty() && spec.font_source == "google" &&
        !spec.font_family.trimmed().isEmpty() && !stinger_is_google_font_cached(spec.font_family)) {
        const QString wanted = spec.font_family;
        stinger_ensure_google_font_async(
            wanted, 700, this, [this, wanted](QString, QString cached_path, QString err) {
                if (!err.isEmpty())
                    return;
                if (m_recipe.value("tagline_font_source").toString() == "google" &&
                    m_recipe.value("tagline_font").toString().compare(wanted, Qt::CaseInsensitive) == 0) {
                    if (m_recipe.value("tagline_font_path").toString().isEmpty())
                        m_recipe["tagline_font_path"] = cached_path;
                    rebuild_brand();
                }
            });
    }
}

// Presets change the look, never the user's own artwork, words, font, or sound file.
QJsonObject StingerStudioDialog::keep_brand(QJsonObject recipe) const
{
    for (const char *key : {"logo_path", "tagline", "tagline_font", "tagline_font_source",
                            "tagline_font_path", "tagline_style", "tagline_color",
                            "tagline_spacing", "sfx_custom_wav_path"})
        recipe[key] = m_recipe.value(key);
    return recipe;
}

void StingerStudioDialog::mark_preset(const QString &id)
{
    for (const auto &tile : m_tiles) {
        if (!tile.preset.isEmpty())
            tile.widget->setChecked(tile.preset.value("id").toString() == id);
    }
}

void StingerStudioDialog::load_preset(const QString &id)
{
    for (const auto &tile : m_tiles) {
        if (tile.preset.value("id").toString() == id && !tile.preset.isEmpty()) {
            replace_recipe(keep_brand(tile.preset.value("recipe").toObject()), true);
            break;
        }
    }
    mark_preset(id);
    restart();
}

void StingerStudioDialog::randomize()
{
    auto *rng = QRandomGenerator::global();
    auto between = [rng](double lo, double hi) {
        return std::round((lo + rng->generateDouble() * (hi - lo)) * 100.0) / 100.0;
    };
    auto chance = [rng](double p) { return rng->generateDouble() < p; };
    auto pick = [rng](const QStringList &list) { return list[rng->bounded(static_cast<int>(list.size()))]; };

    int style = rng->bounded(StingerRenderer::kStyles - 1); // never the current one
    if (style >= style_index(m_recipe.value("style").toString()))
        style++;
    const Palette &pal = kPalettes[rng->bounded(static_cast<int>(std::size(kPalettes)))];

    QJsonObject r = keep_brand(m_defaults);
    r["style"] = kStyles[style].id;
    r["primary_color"] = pal.primary;
    r["secondary_color"] = pal.secondary;
    r["accent_color"] = pal.accent;
    r["easing"] = pick({"snappy_expo", "snappy_expo", "back_overshoot", "smooth_cubic"});
    r["angle_deg"] = rng->bounded(0, 40) + (chance(0.3) ? 180 : 0);
    r["layers"] = rng->bounded(2, 6);
    r["softness"] = between(0.02, 0.14);
    r["iris_sides"] = pick({"0", "3", "4", "6", "8"}).toInt();
    r["fx_motion_blur"] = between(0.35, 0.80);
    r["fx_camera"] = between(0.20, 0.90);
    r["fx_glow"] = between(0.50, 0.85);
    r["fx_anamorphic"] = between(0.10, 0.65);
    r["fx_particles"] = between(0.10, 0.65);
    r["fx_chromatic"] = between(0.05, 0.35);
    r["fx_grunge"] = between(0.05, 0.40);
    r["fx_halftone"] = chance(0.15) ? between(0.10, 0.30) : 0.0;
    r["fx_glitch"] = chance(0.20) ? between(0.15, 0.55) : 0.0;
    r["fx_vhs"] = chance(0.15) ? between(0.20, 0.60) : 0.0;
    r["logo_anim"] = pick({"pop", "slide", "spin", "glitch_in", "fade_pulse", "zoom_impact"});
    r["brand_frame"] = pick({"none", "minimal_line", "tech_brackets", "glow_halo", "pulse_ring"});
    r["sfx_kind"] = kStyles[style].sfx;
    const int hold = rng->bounded(26, 52) * 10;
    r["hold_ms"] = hold;
    r["recommended_duration_ms"] = (hold + rng->bounded(950, 1300)) / 50 * 50;
    replace_recipe(r, true);
    mark_preset(QString());
    restart();
}

// ------------------------------------------------------------------ playback

void StingerStudioDialog::set_playing(bool playing)
{
    if (playing && m_t >= 0.999f) {
        restart();
        return;
    }
    m_playing = playing;
    m_play_btn->setText(playing ? "Pause" : "Play");
    m_clock.restart();
    m_frame_stale = true;
    if (!playing)
        stop_sfx();
}

void StingerStudioDialog::restart()
{
    m_t = 0.0f;
    m_playing = true;
    m_play_btn->setText("Pause");
    m_clock.restart();
    if (m_sound->isChecked() && m_speed == 1.0)
        play_sfx();
}

void StingerStudioDialog::pause_at(float t)
{
    if (m_playing)
        set_playing(false);
    m_t = std::clamp(t, 0.0f, 1.0f);
    m_frame_stale = true;
}

void StingerStudioDialog::tick()
{
    if (!m_engine || !isVisible() || isMinimized())
        return;
    const int duration = duration_of(m_recipe);
    if (m_playing) {
        const double elapsed = std::min<qint64>(m_clock.restart(), 100) * m_speed;
        m_t += static_cast<float>(elapsed / duration);
        // Rest on the new scene for a moment so each loop reads as a cut, not a spin.
        const bool loop = m_loop->isChecked();
        if (m_t > 1.0f + (loop ? 350.0f / duration : 0.0f)) {
            if (loop) {
                restart();
            } else {
                m_t = 1.0f;
                m_playing = false;
                m_play_btn->setText("Play");
                m_frame_stale = true;
            }
        }
    }
    const float t = std::min(m_t, 1.0f);
    m_timeline->set_position(t);
    m_time_label->setText(QString("%1 / %2 ms").arg(static_cast<int>(std::lround(t * duration))).arg(duration));

    if (!m_engine->ready()) {
        m_preview->set_message("The effect file is missing. Reinstall Stinger Studio.");
        return;
    }
    if (!stinger_shader_is_warm(style_index(m_recipe.value("style").toString()))) {
        m_preview->set_message("Preparing effects. This only happens the first time.");
        return;
    }
    m_preview->set_message(QString());
    const QSize size = m_preview->frame_pixels();
    if (m_playing)
        m_preview->set_frame(m_engine->render_queued(m_json, t, duration, size.width(), size.height()));
    else if (m_frame_stale)
        m_preview->set_frame(m_engine->render(m_json, t, duration, size.width(), size.height()));
    m_frame_stale = false;
}

float StingerStudioDialog::still_time(const QJsonObject &recipe) const
{
    StingerFrameUniforms u{};
    stinger_compute_uniforms(serialize(recipe).c_str(), 0.0f, duration_of(recipe), &u);
    return u.hold_start * kStyles[style_index(recipe.value("style").toString())].still;
}

// Draws at most one thumbnail per tick: the hovered one plays, the others get a still when stale.
void StingerStudioDialog::tick_tiles()
{
    if (!m_tile_engine || !m_tile_engine->ready() || !isVisible() || isMinimized())
        return;
    constexpr uint32_t kW = 384, kH = 216;
    auto recipe_of = [this](const Tile &tile) {
        if (!tile.preset.isEmpty())
            return keep_brand(tile.preset.value("recipe").toObject());
        QJsonObject r = m_recipe;
        r["style"] = tile.style;
        return r;
    };
    if (m_hover >= 0 && stinger_shader_is_warm(style_index(m_tiles[m_hover].style))) {
        const QJsonObject recipe = recipe_of(m_tiles[m_hover]);
        const int duration = duration_of(recipe);
        const float t = std::min(1.0f, static_cast<float>(m_hover_clock.elapsed() % (duration + 400)) / duration);
        const QImage frame = m_tile_engine->render_queued(serialize(recipe), t, duration, kW, kH);
        if (m_hover_primed) // the first queued frame may still belong to another tile
            m_tiles[m_hover].widget->set_image(frame);
        m_hover_primed = true;
        return;
    }
    for (auto &tile : m_tiles) {
        if (!tile.stale || tile.widget->visibleRegion().isEmpty() || !stinger_shader_is_warm(style_index(tile.style)))
            continue;
        const QJsonObject recipe = recipe_of(tile);
        tile.widget->set_image(
            m_tile_engine->render(serialize(recipe), still_time(recipe), duration_of(recipe), kW, kH));
        tile.stale = false;
        return;
    }
}

void StingerStudioDialog::refresh_waveform()
{
    QString key;
    for (const char *k : {"sfx_kind", "sfx_custom_wav_path", "sfx_volume_db", "sfx_pitch", "recommended_duration_ms",
                          "hold_ms", "cut_point"})
        key += m_recipe.value(k).toVariant().toString() + "|";
    if (key == m_wave_key)
        return;
    m_wave_key = key;

    constexpr int kRate = 16000, kBins = 140;
    const int duration = duration_of(m_recipe);
    size_t frames = 0;
    float *pcm = stinger_synthesize_sfx_pcm(m_json.c_str(), duration, kRate, &frames);
    QVector<float> peaks(kBins, 0.0f);
    float top = 0.0f;
    const double per_bin = static_cast<double>(duration) * kRate / 1000.0 / kBins;
    for (size_t i = 0; pcm && i < frames; i++) {
        const int bin = static_cast<int>(i / per_bin);
        if (bin >= kBins)
            break;
        peaks[bin] = std::max({peaks[bin], std::abs(pcm[i * 2]), std::abs(pcm[i * 2 + 1])});
        top = std::max(top, peaks[bin]);
    }
    if (pcm)
        stinger_free_pcm(pcm, frames * 2);
    if (top <= 0.0f) {
        m_timeline->set_waveform({});
        return;
    }
    // Volume shows as height, but never so small that the shape disappears.
    const float loud = std::pow(10.0f, static_cast<float>(m_recipe.value("sfx_volume_db").toDouble()) / 40.0f);
    for (float &v : peaks)
        v = v / top * std::max(0.25f, loud);
    m_timeline->set_waveform(peaks);
}

void StingerStudioDialog::play_sfx()
{
    stop_sfx();
    size_t len = 0;
    uint8_t *wav = stinger_synthesize_sfx_wav(m_json.c_str(), static_cast<uint32_t>(duration_of(m_recipe)), &len);
    if (!wav)
        return;
    m_wav.assign(wav, wav + len);
    stinger_free_bytes(wav, len);
#ifdef _WIN32
    if (!m_wav.empty())
        PlaySoundW(reinterpret_cast<LPCWSTR>(m_wav.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#endif
}

void StingerStudioDialog::stop_sfx()
{
#ifdef _WIN32
    if (!m_wav.empty())
        PlaySoundW(nullptr, nullptr, 0); // must stop before the buffer it reads from goes away
#endif
    m_wav.clear();
}

// ------------------------------------------------------------------ OBS

void StingerStudioDialog::on_frontend_event(enum obs_frontend_event event, void *data)
{
    auto *self = static_cast<StingerStudioDialog *>(data);
    switch (event) {
    case OBS_FRONTEND_EVENT_EXIT: // let go of the GPU while it still exists
        self->m_timer.stop();
        self->m_tile_timer.stop();
        self->m_dirty = false;
        self->m_engine.reset();
        self->m_tile_engine.reset();
        break;
    case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
        if (self->m_engine)
            self->m_engine->set_sources(nullptr, nullptr);
        break;
    case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
        self->refresh_scenes();
        self->refresh_transitions();
        break;
    case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
        self->refresh_scenes();
        break;
    case OBS_FRONTEND_EVENT_TRANSITION_LIST_CHANGED:
        self->refresh_transitions();
        break;
    default:
        break;
    }
}

void StingerStudioDialog::refresh_scenes()
{
    QStringList names;
    struct obs_frontend_source_list list{};
    obs_frontend_get_scenes(&list);
    for (size_t i = 0; i < list.sources.num; i++)
        names << QString::fromUtf8(obs_source_get_name(list.sources.array[i]));
    obs_frontend_source_list_free(&list);
    for (auto *combo : {m_scene_a, m_scene_b}) {
        const int kept = combo->currentIndex() > 0 ? static_cast<int>(names.indexOf(combo->currentText())) : -1;
        combo->clear();
        combo->addItem(combo == m_scene_a ? "Sample scene A" : "Sample scene B");
        combo->addItems(names);
        combo->setCurrentIndex(kept + 1);
    }
    apply_preview_scenes();
}

void StingerStudioDialog::apply_preview_scenes()
{
    if (!m_engine)
        return;
    auto source = [this](StudioCombo *combo) {
        const bool live = isVisible() && combo->currentIndex() > 0;
        return SourceRef(live ? obs_get_source_by_name(combo->currentText().toUtf8().constData()) : nullptr);
    };
    const SourceRef a = source(m_scene_a), b = source(m_scene_b);
    m_engine->set_sources(a.ptr, b.ptr);
    m_frame_stale = true;
}

void StingerStudioDialog::refresh_transitions(obs_source_t *focus_transition)
{
    const bool first = m_transition_index < 0;
    const QString previous = m_transition_names.value(m_transition_index);
    QString wanted = previous;
    if (focus_transition) {
        wanted = QString::fromUtf8(obs_source_get_name(focus_transition));
    } else if (first) {
        const SourceRef current(obs_frontend_get_current_transition());
        if (current.ptr)
            wanted = QString::fromUtf8(obs_source_get_name(current.ptr));
    }
    if (!first && wanted != previous && !resolve_unsaved())
        wanted = previous;

    m_transition_names.clear();
    for_each_stinger([this](obs_source_t *, const QString &name) { m_transition_names << name; });
    m_transition_combo->clear();
    m_transition_combo->addItems(m_transition_names);
    m_transition_combo->setEnabled(!m_transition_names.isEmpty());
    if (m_transition_names.isEmpty()) {
        m_transition_index = -1;
        m_transition_combo->addItem("No Stinger Studio transition yet");
        set_status("Add one in OBS under Scene Transitions to use this design.", "info");
        return;
    }
    m_transition_index = std::max(0, static_cast<int>(m_transition_names.indexOf(wanted)));
    m_transition_combo->setCurrentIndex(m_transition_index);
    if (first && m_dirty)
        set_dirty(true); // a design started before the transition existed is kept, ready to apply
    else if (m_transition_names[m_transition_index] != previous)
        load_selected_transition();
}

void StingerStudioDialog::load_selected_transition()
{
    const SourceRef src = find_stinger(m_transition_names.value(m_transition_index));
    if (!src.ptr)
        return;
    m_undo.clear();
    m_redo.clear();
    m_last_key.clear();
    replace_recipe(parse(stinger_get_source_recipe_json(src.ptr)), false);
    mark_preset(QString());
    m_dirty = false;
    set_status("", "info");
    restart();
}

bool StingerStudioDialog::apply_to_obs()
{
    const SourceRef src = find_stinger(m_transition_names.value(m_transition_index));
    if (!src.ptr) {
        QMessageBox::information(this, "No Stinger Studio transition",
                                 "In OBS, open Scene Transitions, choose +, and add Stinger Studio. "
                                 "Then come back here and choose Apply to OBS. Your design stays open.");
        return false;
    }
    stinger_accept_open_properties_dialogs(src.ptr);
    stinger_apply_recipe_to_source(src.ptr, m_json);
    const SourceRef current(obs_frontend_get_current_transition());
    if (m_sync_duration->isChecked() && current.ptr == src.ptr)
        obs_frontend_set_transition_duration(duration_of(m_recipe));
    obs_frontend_save();

    const QJsonObject readback = parse(stinger_get_source_recipe_json(src.ptr));
    const bool persisted = readback.value("style") == m_recipe.value("style");
    m_dirty = !persisted;
    if (!persisted) {
        set_status("Apply failed — check OBS log", "edit");
        return false;
    }
    if (current.ptr == src.ptr)
        set_status("Applied", "good");
    else
        set_status("Applied (select it in Scene Transitions)", "good");
    return true;
}

void StingerStudioDialog::set_dirty(bool dirty)
{
    m_dirty = dirty;
    if (dirty && m_transition_index >= 0)
        set_status("Not applied yet", "edit");
}

void StingerStudioDialog::set_status(const QString &text, const char *tone)
{
    m_status->setText(text);
    m_status->setProperty("tone", tone);
    m_status->style()->unpolish(m_status);
    m_status->style()->polish(m_status);
}

// Asks about edits that have not been applied. False means stay where we are.
bool StingerStudioDialog::resolve_unsaved()
{
    if (!m_dirty || m_transition_index < 0)
        return true;
    const auto choice = QMessageBox::question(
        this, "Apply your changes?",
        QString("Your changes to \"%1\" have not been applied to OBS.").arg(m_transition_names.value(m_transition_index)),
        QMessageBox::Apply | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Apply);
    if (choice == QMessageBox::Cancel)
        return false;
    if (choice == QMessageBox::Apply)
        return apply_to_obs();
    m_dirty = false;
    return true;
}

void StingerStudioDialog::import_recipe()
{
    const QString path = QFileDialog::getOpenFileName(this, "Import a stinger", QString(), "Stinger preset (*.json)");
    if (path.isEmpty())
        return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "Import failed", "The file could not be read.");
        return;
    }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (!o.contains("style") || !o.contains("accent_color")) {
        QMessageBox::warning(this, "Import failed", "This file is not a Stinger Studio preset.");
        return;
    }
    replace_recipe(o, true);
    mark_preset(QString());
    restart();
}

void StingerStudioDialog::export_recipe()
{
    const QString path =
        QFileDialog::getSaveFileName(this, "Export this stinger", "my-stinger.json", "Stinger preset (*.json)");
    if (path.isEmpty())
        return;
    QFile f(path);
    const QByteArray data = QByteArray::fromStdString(m_json);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(data) != data.size() || !f.flush())
        QMessageBox::warning(this, "Export failed", "The file could not be written.");
}

// ------------------------------------------------------------------ window

void StingerStudioDialog::show_page(int index) { m_tabs->setCurrentIndex(index); }

void StingerStudioDialog::close_without_asking()
{
    m_dirty = false;
    close();
}

void StingerStudioDialog::closeEvent(QCloseEvent *e)
{
    // QDialog's own handler calls reject(), which would come straight back here.
    e->setAccepted(resolve_unsaved());
}

void StingerStudioDialog::reject() { close(); }

void StingerStudioDialog::showEvent(QShowEvent *e)
{
    QDialog::showEvent(e);
    m_clock.restart();
    m_timer.start();
    m_tile_timer.start();
    apply_preview_scenes();
}

void StingerStudioDialog::hideEvent(QHideEvent *e)
{
    m_timer.stop();
    m_tile_timer.stop();
    stop_sfx();
    if (m_engine)
        m_engine->set_sources(nullptr, nullptr); // stop keeping those scenes active
    QDialog::hideEvent(e);
}

void StingerStudioDialog::resizeEvent(QResizeEvent *e)
{
    QDialog::resizeEvent(e);
    m_frame_stale = true;
}

void StingerStudioDialog::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Space && !e->isAutoRepeat())
        set_playing(!m_playing);
    else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
        e->accept(); // Enter commits a field; it must not press a button
    else
        QDialog::keyPressEvent(e);
}
