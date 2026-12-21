// Developer tool: renders presets through the real shader, outside OBS.
//
//   stinger_render sheet <out.png> [preset-id|all] [logo.png|-] [tagline] [t,t,t...] [WxH]
//   stinger_render check                 pass-through and coverage checks for every style
//   stinger_render warmup                background compile path used by the plugin
//   stinger_render dialog <out.png> [page 0-4] [preset-id|-] [t] [WxH]   screenshot of the editor
//   stinger_render ui                    drives the editor with input events and checks the result
//   stinger_render live <out.png> [preset-id]   the real transition source between two sources
//   stinger_render bench                 GPU cost per style at 1080p
//
// Needs obs.dll and Qt6 on PATH (the OBS install's bin\64bit folder has both).

#include "StingerPreview.h"
#include "StingerStudioDialog.h"
#include "StingerTransition.h"
#include "stinger_ffi.h"

#include <obs-module.h>
#include <util/platform.h>

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSlider>

#include <cstdio>
#include <cstdlib>
#include <memory>

OBS_DECLARE_MODULE()

void stinger_open_studio_editor(obs_source_t *) {}
std::string stinger_effect_path() { return qEnvironmentVariable("STINGER_EFFECT", STINGER_EFFECT_PATH).toStdString(); }

namespace {

QJsonArray presets()
{
    char *raw = stinger_presets_json();
    const QJsonArray out = QJsonDocument::fromJson(QByteArray(raw)).array();
    stinger_free_string(raw);
    return out;
}

std::string to_json(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

bool start_obs()
{
    const QString root = qEnvironmentVariable("OBS_ROOT", "C:/Program Files/obs-studio");
    base_set_log_handler([](int level, const char *msg, va_list args, void *) {
        if (level <= LOG_WARNING) {
            vfprintf(stderr, msg, args);
            fputc('\n', stderr);
        }
    }, nullptr);
    if (!obs_startup("en-US", nullptr, nullptr))
        return false;
    obs_add_data_path((root + "/data/libobs/").toUtf8().constData());
    obs_video_info ovi{};
    const QByteArray module = (root + "/bin/64bit/libobs-d3d11.dll").toUtf8();
    ovi.graphics_module = module.constData();
    ovi.fps_num = 60;
    ovi.fps_den = 1;
    ovi.base_width = ovi.output_width = 1280;
    ovi.base_height = ovi.output_height = 720;
    ovi.output_format = VIDEO_FORMAT_NV12;
    ovi.colorspace = VIDEO_CS_709;
    ovi.range = VIDEO_RANGE_PARTIAL;
    ovi.gpu_conversion = true;
    ovi.scale_type = OBS_SCALE_BICUBIC;
    return obs_reset_video(&ovi) == OBS_VIDEO_SUCCESS;
}

double mean_abs_diff(const QImage &a, const QImage &b, int *worst = nullptr)
{
    double sum = 0.0;
    int peak = 0;
    for (int y = 0; y < a.height(); y++) {
        const uint8_t *pa = a.constScanLine(y), *pb = b.constScanLine(y);
        for (int x = 0; x < a.width() * 4; x++) {
            if (x % 4 == 3)
                continue;
            const int d = std::abs(pa[x] - pb[x]);
            sum += d;
            peak = std::max(peak, d);
        }
    }
    if (worst)
        *worst = peak;
    return sum / (a.width() * a.height() * 3.0);
}

int sheet(StingerPreviewEngine &engine, const QStringList &args)
{
    const QString which = args.value(3, "all");
    const QString logo = args.value(4, "-");
    engine.set_brand(stinger_build_brand_image(logo == "-" ? QString() : logo, args.value(5)));
    const QStringList times = args.value(6, "0.12,0.20,0.27,0.34,0.5,0.68,0.76,0.86").split(',');
    const QStringList size = args.value(7, "480x270").split('x');
    const int w = size[0].toInt(), h = size[1].toInt();

    QJsonArray rows;
    for (const auto &p : presets()) {
        if (which == "all" || which.split(',').contains(p.toObject().value("id").toString()))
            rows.append(p);
    }
    QImage out(static_cast<int>(times.size()) * w, static_cast<int>(rows.size()) * h, QImage::Format_RGB32);
    QPainter p(&out);
    for (int r = 0; r < rows.size(); r++) {
        const QJsonObject recipe = rows[r].toObject().value("recipe").toObject();
        for (int c = 0; c < times.size(); c++)
            p.drawImage(c * w, r * h, engine.render(to_json(recipe), times[c].toFloat(),
                        recipe.value("recommended_duration_ms").toInt(), w, h));
    }
    p.end();
    return out.save(args.value(2)) ? 0 : 1;
}

int check(StingerPreviewEngine &engine)
{
    const uint32_t w = 1280, h = 720;
    const QImage a = stinger_sample_scene(false, w, h).convertToFormat(QImage::Format_RGBX8888);
    const QImage b = stinger_sample_scene(true, w, h).convertToFormat(QImage::Format_RGBX8888);
    int failures = 0;
    for (const auto &pv : presets()) {
        const QJsonObject preset = pv.toObject();
        QJsonObject r = preset.value("recipe").toObject();
        const uint32_t dur = r.value("recommended_duration_ms").toInt();
        int pa = 0, pb = 0;
        mean_abs_diff(engine.render(to_json(r), 0.0f, dur, w, h), a, &pa);
        mean_abs_diff(engine.render(to_json(r), 1.0f, dur, w, h), b, &pb);
        const double ease_in = mean_abs_diff(engine.render(to_json(r), 0.012f, dur, w, h), a);
        const double ease_out = mean_abs_diff(engine.render(to_json(r), 0.988f, dur, w, h), b);

        // The swap must be invisible: with random noise off, the frames either side should match.
        for (const char *noisy : {"fx_glitch", "fx_vhs", "fx_grunge", "fx_particles"})
            r[noisy] = 0.0;
        const float cut = static_cast<float>(r.value("cut_point").toDouble());
        const double swap = mean_abs_diff(engine.render(to_json(r), cut - 0.0005f, dur, w, h),
                                          engine.render(to_json(r), cut + 0.0005f, dur, w, h));
        const bool ok = pa <= 1 && pb <= 1 && swap < 2.5 && ease_in < 6.0 && ease_out < 6.0;
        failures += !ok;
        printf("%-4s %-16s start %d  end %d  first %.2f  last %.2f  swap %.2f\n", ok ? "ok" : "FAIL",
               qPrintable(preset.value("id").toString()), pa, pb, ease_in, ease_out, swap);
    }
    return failures ? 1 : 0;
}

int dialog(const QStringList &args)
{
    auto spin = [](int ms) {
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < ms) {
            QApplication::processEvents(QEventLoop::AllEvents, 10);
            os_sleep_ms(1);
        }
    };
    stinger_shader_warmup_start(STINGER_EFFECT_PATH);
    bool saved = false;
    {
        StingerStudioDialog window(STINGER_EFFECT_PATH);
        window.setAttribute(Qt::WA_DontShowOnScreen);
        const QStringList size = args.value(6, "1320x800").split('x');
        window.resize(size[0].toInt(), size[1].toInt());
        window.refresh_transitions();
        window.show_page(args.value(3, "0").toInt());
        window.show();
        while (!stinger_shader_is_warm(StingerRenderer::kStyles - 1))
            spin(20);
        if (args.value(4, "-") != "-")
            window.load_preset(args.value(4));
        spin(1500);
        window.pause_at(args.value(5, "0.5").toFloat());
        spin(300);
        saved = window.grab().save(args.value(2));
        window.close_without_asking();
    }
    stinger_shader_warmup_stop();
    return saved ? 0 : 1;
}

// Drives the editor with real input events and checks what it does to the recipe.
int ui_check()
{
    stinger_shader_warmup_start(STINGER_EFFECT_PATH);
    while (!stinger_shader_is_warm(StingerRenderer::kStyles - 1))
        os_sleep_ms(20);
    int failures = 0;
    auto expect = [&failures](bool ok, const char *what) {
        printf("%-4s %s\n", ok ? "ok" : "FAIL", what);
        failures += !ok;
    };
    auto settle = [](int ms) {
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < ms) {
            QApplication::processEvents(QEventLoop::AllEvents, 5);
            os_sleep_ms(1);
        }
    };
    auto mouse = [](QWidget *w, QEvent::Type type, const QPointF &pos) {
        const bool up = type == QEvent::MouseButtonRelease;
        QMouseEvent e(type, pos, w->mapToGlobal(pos), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                      up ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(w, &e);
    };
    auto key = [](QWidget *w, int code, const QString &text = QString()) {
        QKeyEvent e(QEvent::KeyPress, code, Qt::NoModifier, text);
        QApplication::sendEvent(w, &e);
    };
    {
        StingerStudioDialog window(STINGER_EFFECT_PATH);
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.show();
        settle(200);
        auto recipe = [&window]() { return QJsonDocument::fromJson(QByteArray::fromStdString(window.recipe_json())).object(); };
        auto button = [&window](const QString &text) {
            for (auto *b : window.findChildren<QPushButton *>()) {
                if (b->text() == text)
                    return b;
            }
            return static_cast<QPushButton *>(nullptr);
        };
        auto named = [&window](const QString &name) {
            for (auto *w : window.findChildren<QWidget *>()) {
                if (w->accessibleName() == name)
                    return w;
            }
            return static_cast<QWidget *>(nullptr);
        };

        auto *tagline = qobject_cast<QLineEdit *>(named("Tagline"));
        key(tagline, Qt::Key_H, "H");
        key(tagline, Qt::Key_I, "I");
        expect(recipe().value("tagline") == "HI", "typing a tagline updates the recipe");
        const bool playing = button("Pause") != nullptr;
        key(tagline, Qt::Key_Space, " ");
        expect((button("Pause") != nullptr) == playing, "Space in a text field types a space");
        key(&window, Qt::Key_Space, " ");
        expect((button("Pause") != nullptr) != playing, "Space elsewhere toggles playback");

        window.load_preset("shatter_strike");
        expect(recipe().value("style") == "shatter_glass", "a preset sets its style");
        expect(recipe().value("tagline").toString().startsWith("HI"), "a preset keeps my tagline");
        button("Undo")->click();
        expect(recipe().value("style") == "ribbon_slash", "undo restores the previous look");
        button("Redo")->click();
        expect(recipe().value("style") == "shatter_glass", "redo brings it back");

        window.load_preset("plexus_smoke"); // 1400 ms, 350 ms hold, cut at 50 %
        auto *timeline = named("Timeline");
        const double left = 8, span = timeline->width() - 16;
        const double edge = left + span * (0.5 - 350.0 / 1400 / 2);
        mouse(timeline, QEvent::MouseButtonPress, {edge, 40});
        for (double t = 0.36; t >= 0.30; t -= 0.01)
            mouse(timeline, QEvent::MouseMove, {left + span * t, 40});
        mouse(timeline, QEvent::MouseMove, {left + span * 0.30, 40});
        mouse(timeline, QEvent::MouseButtonRelease, {left + span * 0.30, 40});
        expect(std::abs(recipe().value("hold_ms").toInt() - 560) <= 10, "dragging a hold edge changes the hold");
        expect(qobject_cast<QSlider *>(named("Logo hold"))->value() == recipe().value("hold_ms").toInt(),
               "the hold slider follows the timeline");
        button("Undo")->click();
        expect(recipe().value("hold_ms").toInt() == 350, "the whole drag is one undo step");

        auto *glow = qobject_cast<QSlider *>(named("Glow"));
        glow->setValue(10);
        expect(std::abs(recipe().value("fx_glow").toDouble() - 0.10) < 0.001, "a slider writes its value");
        mouse(glow, QEvent::MouseButtonDblClick, {5, 5});
        expect(glow->value() == 72, "double-click resets a slider");

        bool sane = true;
        for (int i = 0; i < 60; i++) {
            const QString before = recipe().value("style").toString();
            button("Surprise me")->click();
            settle(25);
            sane &= recipe().value("style").toString() != before && recipe().value("tagline").toString().startsWith("HI") &&
                    recipe().value("hold_ms").toInt() < recipe().value("recommended_duration_ms").toInt() / 2;
        }
        expect(sane, "Surprise me always changes the style and keeps my tagline");

        // Regression test: applying a non-default recipe to the transition source persists cleanly.
        if (!obs_source_get_display_name(STINGER_SOURCE_ID))
            stinger_register_transition();
        obs_source_t *tr = obs_source_create_private(STINGER_SOURCE_ID, "apply_test", nullptr);
        window.load_preset("shatter_strike");
        const std::string applied_json = window.recipe_json();
        stinger_apply_recipe_to_source(tr, applied_json);
        obs_data_t *tr_settings = obs_source_get_settings(tr);
        const char *stored = tr_settings ? obs_data_get_string(tr_settings, "recipe_json") : "";
        const QJsonObject readback = QJsonDocument::fromJson(QByteArray::fromStdString(stinger_get_source_recipe_json(tr))).object();
        const QJsonObject raw_readback = QJsonDocument::fromJson(QByteArray(stored)).object();
        expect(readback.value("style") == "shatter_glass" && raw_readback.value("style") == "shatter_glass",
               "applying a non-default recipe persists to transition settings");

        // Verify all 5 tagline styles render crisp non-null RGBA8888 brand images.
        bool brand_styles_ok = true;
        for (const char *ts : {"chrome", "solid_white", "accent", "accent_gradient", "custom"}) {
            StingerBrandSpec spec;
            spec.tagline = "LIVE NOW";
            spec.tagline_style = ts;
            spec.accent_color = "#3CA0FF";
            spec.tagline_color = "#FF3350";
            spec.tagline_spacing = 112.0;
            const QImage img = stinger_build_brand_image(spec);
            brand_styles_ok &= (!img.isNull() && img.width() > 200 && img.height() > 100);
        }
        expect(brand_styles_ok, "all five tagline styles render crisp brand images");
        if (tr_settings)
            obs_data_release(tr_settings);
        if (tr)
            obs_source_release(tr);

        window.close_without_asking();
        expect(!window.isVisible(), "the window closes");
    }
    stinger_shader_warmup_stop();
    return failures ? 1 : 0;
}

// Runs the real OBS transition source between two test sources, in real time.
int live(const QStringList &args)
{
    struct Card {
        gs_texture_t *tex;
    };
    obs_source_info card{};
    card.id = "stinger_test_card";
    card.type = OBS_SOURCE_TYPE_INPUT;
    card.output_flags = OBS_SOURCE_VIDEO;
    card.get_name = [](void *) { return "Test card"; };
    card.create = [](obs_data_t *settings, obs_source_t *) -> void * {
        const QImage img = stinger_sample_scene(obs_data_get_bool(settings, "second"), 1280, 720);
        const uint8_t *bits = img.constBits();
        obs_enter_graphics();
        auto *c = new Card{gs_texture_create(1280, 720, GS_RGBA, 1, &bits, 0)};
        obs_leave_graphics();
        return c;
    };
    card.destroy = [](void *data) {
        obs_enter_graphics();
        gs_texture_destroy(static_cast<Card *>(data)->tex);
        obs_leave_graphics();
        delete static_cast<Card *>(data);
    };
    card.get_width = [](void *) -> uint32_t { return 1280; };
    card.get_height = [](void *) -> uint32_t { return 720; };
    card.video_render = [](void *data, gs_effect_t *effect) {
        gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), static_cast<Card *>(data)->tex);
        gs_draw_sprite(static_cast<Card *>(data)->tex, 0, 1280, 720);
    };
    obs_register_source(&card);
    stinger_register_transition();

    obs_data_t *second = obs_data_create();
    obs_data_set_bool(second, "second", true);
    obs_source_t *a = obs_source_create_private("stinger_test_card", "a", nullptr);
    obs_source_t *b = obs_source_create_private("stinger_test_card", "b", second);
    obs_data_release(second);
    obs_source_t *transition = obs_source_create_private(STINGER_SOURCE_ID, "t", nullptr);
    QJsonObject recipe;
    for (const auto &p : presets()) {
        if (p.toObject().value("id").toString() == args.value(3, "hex_aperture"))
            recipe = p.toObject().value("recipe").toObject();
    }
    recipe["tagline"] = "LIVE";
    stinger_apply_recipe_to_source(transition, to_json(recipe));
    obs_transition_set_size(transition, 1280, 720);
    obs_transition_set(transition, a);
    obs_source_inc_active(transition);

    const int duration = recipe.value("recommended_duration_ms").toInt();
    obs_enter_graphics();
    gs_texrender_t *target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    gs_stagesurf_t *stage = gs_stagesurface_create(1280, 720, GS_RGBA);
    obs_leave_graphics();
    QImage out(640 * 6, 360, QImage::Format_RGB32);
    QPainter p(&out);
    QElapsedTimer clock;
    const double at[] = {-1.0, 0.12, 0.22, 0.5, 0.8, 1.15};
    for (int i = 0; i < 6; i++) {
        if (i == 1) {
            obs_transition_start(transition, OBS_TRANSITION_MODE_AUTO, duration, b);
            clock.start();
        }
        if (i == 0)
            os_sleep_ms(100); // let libobs tick the new sources once
        while (i > 0 && clock.elapsed() < at[i] * duration)
            os_sleep_ms(1);
        obs_enter_graphics();
        gs_texrender_reset(target);
        if (gs_texrender_begin(target, 1280, 720)) {
            gs_ortho(0, 1280, 0, 720, -100, 100);
            obs_source_video_render(transition);
            gs_texrender_end(target);
        }
        gs_stage_texture(stage, gs_texrender_get_texture(target));
        uint8_t *data = nullptr;
        uint32_t line = 0;
        if (gs_stagesurface_map(stage, &data, &line)) {
            p.drawImage(QRect(i * 640, 0, 640, 360), QImage(data, 1280, 720, line, QImage::Format_RGBX8888));
            gs_stagesurface_unmap(stage);
        }
        obs_leave_graphics();
    }
    p.end();
    obs_enter_graphics();
    gs_texrender_destroy(target);
    gs_stagesurface_destroy(stage);
    obs_leave_graphics();
    obs_source_dec_active(transition);
    obs_transition_clear(transition);
    obs_source_release(transition);
    obs_source_release(a);
    obs_source_release(b);
    return out.save(args.value(2)) ? 0 : 1;
}

int bench(StingerPreviewEngine &engine)
{
    for (const auto &pv : presets()) {
        const QJsonObject preset = pv.toObject();
        const QJsonObject r = preset.value("recipe").toObject();
        const std::string json = to_json(r);
        const uint32_t dur = r.value("recommended_duration_ms").toInt();
        double ms[2];
        const float at[2] = {0.27f, 0.5f};
        for (int i = 0; i < 2; i++) {
            obs_enter_graphics();
            gs_timer_range_t *range = gs_timer_range_create();
            gs_timer_t *timer = gs_timer_create();
            obs_leave_graphics();
            engine.render(json, at[i], dur, 1920, 1080);
            obs_enter_graphics();
            gs_timer_range_begin(range);
            gs_timer_begin(timer);
            for (int k = 0; k < 10; k++)
                engine.draw(json, at[i], dur, 1920, 1080, true, true);
            gs_timer_end(timer);
            gs_timer_range_end(range);
            bool disjoint = false;
            uint64_t freq = 0, ticks = 0;
            while (!gs_timer_range_get_data(range, &disjoint, &freq)) {}
            while (!gs_timer_get_data(timer, &ticks)) {}
            ms[i] = freq ? 1000.0 * ticks / freq / 10.0 : -1.0;
            gs_timer_destroy(timer);
            gs_timer_range_destroy(range);
            obs_leave_graphics();
        }
        printf("%-16s moving %.2f ms   held %.2f ms\n", qPrintable(preset.value("id").toString()), ms[0], ms[1]);
    }
    return 0;
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (!start_obs()) {
        fprintf(stderr, "could not start libobs / D3D11\n");
        return 2;
    }
    int rc = 1;
    {
        StingerPreviewEngine engine(stinger_effect_path());
        const QStringList args = app.arguments();
        const QString mode = args.value(1);
        if (!engine.ready() && mode != "live")
            rc = 2;
        else if (mode == "sheet")
            rc = sheet(engine, args);
        else if (mode == "dialog")
            rc = dialog(args);
        else if (mode == "ui")
            rc = ui_check();
        else if (mode == "live")
            rc = live(args);
        else if (mode == "check")
            rc = check(engine);
        else if (mode == "warmup") {
            QElapsedTimer clock;
            clock.start();
            stinger_shader_warmup_start(STINGER_EFFECT_PATH);
            while (!stinger_shader_is_warm(StingerRenderer::kStyles - 1))
                os_sleep_ms(20);
            printf("all styles warm after %lld ms\n", static_cast<long long>(clock.elapsed()));
            clock.restart();
            for (const auto &p : presets())
                engine.render(to_json(p.toObject().value("recipe").toObject()), 0.5f, 1400, 320, 180);
            printf("then loaded and drawn on the main device in %lld ms\n", static_cast<long long>(clock.elapsed()));
            stinger_shader_warmup_stop();
            rc = 0;
        } else if (mode == "bench")
            rc = bench(engine);
        else
            fprintf(stderr, "usage: stinger_render sheet|check|warmup|bench|dialog|ui|live ...\n");
    }
    obs_shutdown();
    if (bnum_allocs() != 0)
        printf("note: %ld libobs allocations left at exit\n", bnum_allocs());
    return rc;
}
