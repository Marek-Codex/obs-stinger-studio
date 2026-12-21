#include "StingerFonts.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#endif

#include <QButtonGroup>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMetaObject>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <thread>

namespace {

std::mutex g_font_mutex;
QHash<QString, QString> g_registered_fonts; // normalized path -> Qt family name
std::mutex g_catalog_mutex;
QVector<GoogleFontEntry> g_memory_catalog;

struct FeaturedDef {
    const char *family;
    const char *category;
    int weight;
};

constexpr FeaturedDef kFeatured[] = {
    {"Orbitron", "Display", 800},          {"Chakra Petch", "Display", 700},
    {"Rajdhani", "Sans Serif", 700},       {"Audiowide", "Display", 400},
    {"Bebas Neue", "Display", 400},        {"Anton", "Display", 400},
    {"Russo One", "Display", 400},         {"Black Ops One", "Display", 400},
    {"Bungee", "Display", 400},            {"Syne", "Display", 800},
    {"Oswald", "Sans Serif", 700},         {"Space Grotesk", "Sans Serif", 700},
    {"Teko", "Display", 700},              {"Barlow Condensed", "Sans Serif", 800},
    {"Exo 2", "Sans Serif", 800},          {"JetBrains Mono", "Monospace", 800},
    {"Permanent Marker", "Handwriting", 400}, {"Rubik Glitch", "Display", 400},
    {"Syncopate", "Display", 700},         {"Michroma", "Display", 400},
};

bool is_featured_family(const QString &family)
{
    for (const auto &f : kFeatured) {
        if (family.compare(QLatin1String(f.family), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

QString slugify_family(const QString &family)
{
    QString out;
    out.reserve(family.size());
    for (QChar ch : family.toLower()) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'))
            out.append(ch);
        else if (ch == ' ' || ch == '-' || ch == '_')
            out.append('-');
    }
    if (out.isEmpty())
        out = "font";
    return out;
}

bool has_valid_font_magic(const QByteArray &data)
{
    if (data.size() < 64)
        return false;
    const auto *b = reinterpret_cast<const unsigned char *>(data.constData());
    const bool ttf = (b[0] == 0x00 && b[1] == 0x01 && b[2] == 0x00 && b[3] == 0x00);
    const bool otf = std::memcmp(b, "OTTO", 4) == 0;
    const bool true_tag = std::memcmp(b, "true", 4) == 0;
    const bool ttc = std::memcmp(b, "ttcf", 4) == 0;
    return ttf || otf || true_tag || ttc;
}

bool is_valid_font_file(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() < 64)
        return false;
    return has_valid_font_magic(f.read(64));
}

bool write_bytes_atomic(const QString &path, const QByteArray &bytes)
{
    const QString tmp = path + ".tmp";
    {
        QFile f(tmp);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return false;
        if (f.write(bytes) != bytes.size() || !f.flush()) {
            f.close();
            QFile::remove(tmp);
            return false;
        }
    }
    QFile::remove(path);
    if (!QFile::rename(tmp, path)) {
        QFile::remove(tmp);
        return false;
    }
    return true;
}

#ifdef _WIN32
struct WinHttpHandle {
    HINTERNET h = nullptr;
    explicit WinHttpHandle(HINTERNET handle = nullptr) : h(handle) {}
    ~WinHttpHandle()
    {
        if (h)
            WinHttpCloseHandle(h);
    }
    WinHttpHandle(const WinHttpHandle &) = delete;
    WinHttpHandle &operator=(const WinHttpHandle &) = delete;
};

QByteArray http_get_bytes(const QString &host, const QString &path, const QString &user_agent,
                          int max_bytes, QString *error_out)
{
    const std::wstring w_ua = user_agent.toStdWString();
    const std::wstring w_host = host.toStdWString();
    const std::wstring w_path = path.toStdWString();

    WinHttpHandle session(WinHttpOpen(w_ua.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session.h) {
        if (error_out)
            *error_out = "Could not initialize Windows HTTP client.";
        return {};
    }
    WinHttpSetTimeouts(session.h, 12000, 12000, 12000, 12000);

    WinHttpHandle conn(WinHttpConnect(session.h, w_host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!conn.h) {
        if (error_out)
            *error_out = QString("Could not connect to %1.").arg(host);
        return {};
    }

    WinHttpHandle req(WinHttpOpenRequest(conn.h, L"GET", w_path.c_str(), nullptr,
                                         WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                         WINHTTP_FLAG_SECURE));
    if (!req.h) {
        if (error_out)
            *error_out = "Could not create HTTPS request.";
        return {};
    }

    if (!WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0,
                            0) ||
        !WinHttpReceiveResponse(req.h, nullptr)) {
        if (error_out)
            *error_out = "Network request failed (offline or blocked).";
        return {};
    }

    DWORD status = 0;
    DWORD status_len = sizeof(status);
    if (!WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_len,
                             WINHTTP_NO_HEADER_INDEX) ||
        status != 200) {
        if (error_out)
            *error_out = QString("Server returned HTTP %1.").arg(status);
        return {};
    }

    QByteArray out;
    DWORD avail = 0;
    do {
        avail = 0;
        if (!WinHttpQueryDataAvailable(req.h, &avail))
            break;
        if (avail == 0)
            break;
        if (out.size() + static_cast<int>(avail) > max_bytes) {
            if (error_out)
                *error_out = "Download exceeded size limit.";
            return {};
        }
        const int old = out.size();
        out.resize(old + static_cast<int>(avail));
        DWORD read = 0;
        if (!WinHttpReadData(req.h, out.data() + old, avail, &read)) {
            if (error_out)
                *error_out = "Connection interrupted while downloading.";
            return {};
        }
        out.resize(old + static_cast<int>(read));
    } while (avail > 0);
    return out;
}
#else
QByteArray http_get_bytes(const QString &, const QString &, const QString &, int, QString *error_out)
{
    if (error_out)
        *error_out = "Google Fonts download is only supported on Windows.";
    return {};
}
#endif

int pick_best_weight(const QJsonObject &fonts_obj)
{
    static constexpr int kPrefs[] = {900, 800, 700, 600, 500, 400};
    for (int w : kPrefs) {
        if (fonts_obj.contains(QString::number(w)))
            return w;
    }
    return 400;
}

QVector<GoogleFontEntry> parse_google_metadata(const QByteArray &raw)
{
    const int brace = raw.indexOf('{');
    if (brace < 0)
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(raw.mid(brace));
    if (!doc.isObject())
        return {};
    const QJsonArray list = doc.object().value("familyMetadataList").toArray();
    QVector<GoogleFontEntry> out;
    out.reserve(list.size());
    for (const QJsonValue &v : list) {
        const QJsonObject o = v.toObject();
        const QString family = o.value("family").toString().trimmed();
        if (family.isEmpty())
            continue;
        bool has_latin = false;
        for (const QJsonValue &sub : o.value("subsets").toArray()) {
            if (sub.toString() == "latin") {
                has_latin = true;
                break;
            }
        }
        if (!has_latin)
            continue;
        QString cat = o.value("category").toString("Sans Serif");
        for (const QJsonValue &cl : o.value("classifications").toArray()) {
            if (cl.toString() == "Display") {
                cat = "Display";
                break;
            }
        }
        GoogleFontEntry e;
        e.family = family;
        e.category = cat;
        e.best_weight = pick_best_weight(o.value("fonts").toObject());
        e.popularity = o.value("popularity").toInt(9999);
        e.featured = is_featured_family(family);
        out.push_back(e);
    }
    std::sort(out.begin(), out.end(), [](const GoogleFontEntry &a, const GoogleFontEntry &b) {
        if (a.featured != b.featured)
            return a.featured;
        if (a.popularity != b.popularity)
            return a.popularity < b.popularity;
        return a.family.compare(b.family, Qt::CaseInsensitive) < 0;
    });
    return out;
}

QVector<GoogleFontEntry> read_cached_catalog(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray())
        return {};
    QVector<GoogleFontEntry> out;
    for (const QJsonValue &v : doc.array()) {
        const QJsonObject o = v.toObject();
        GoogleFontEntry e;
        e.family = o.value("f").toString();
        e.category = o.value("c").toString("Sans Serif");
        e.best_weight = o.value("w").toInt(700);
        e.popularity = o.value("p").toInt(9999);
        e.featured = o.value("s").toBool(false);
        if (!e.family.isEmpty())
            out.push_back(e);
    }
    return out;
}

void write_cached_catalog(const QString &path, const QVector<GoogleFontEntry> &entries)
{
    QJsonArray arr;
    for (const auto &e : entries) {
        QJsonObject o;
        o["f"] = e.family;
        o["c"] = e.category;
        o["w"] = e.best_weight;
        o["p"] = e.popularity;
        if (e.featured)
            o["s"] = true;
        arr.append(o);
    }
    write_bytes_atomic(path, QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

QString extract_font_url_from_css(const QByteArray &css)
{
    static const QRegularExpression rx(
        QStringLiteral(R"(url\((https://fonts\.gstatic\.com/[^)\s]+\.(?:ttf|otf))\))"));
    QRegularExpressionMatchIterator it = rx.globalMatch(QString::fromUtf8(css));
    QString found;
    while (it.hasNext()) {
        found = it.next().captured(1);
    }
    return found;
}

QVector<GoogleFontEntry> merge_featured_with_cached_disk()
{
    QVector<GoogleFontEntry> out = stinger_featured_google_fonts();
    QDir dir(stinger_font_cache_dir());
    for (const QFileInfo &fi : dir.entryInfoList({"*.ttf", "*.otf"}, QDir::Files)) {
        const QString base = fi.baseName().replace('-', ' ');
        bool exists = false;
        for (const auto &e : out) {
            if (slugify_family(e.family) == fi.baseName().toLower()) {
                exists = true;
                break;
            }
        }
        if (!exists && !base.isEmpty()) {
            QString title = base;
            title[0] = title[0].toUpper();
            out.push_back({title, "Display", 700, 9999, false});
        }
    }
    return out;
}

} // namespace

QString stinger_font_cache_dir()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        base = QDir::homePath() + "/AppData/Roaming/obs-stinger-studio";
    else if (!base.endsWith("obs-stinger-studio", Qt::CaseInsensitive))
        base = QFileInfo(base).absolutePath() + "/obs-stinger-studio";
    const QString dir = base + "/fonts";
    QDir().mkpath(dir);
    return dir;
}

QString stinger_google_font_cache_path(const QString &family)
{
    return stinger_font_cache_dir() + "/" + slugify_family(family) + ".ttf";
}

bool stinger_is_google_font_cached(const QString &family)
{
    const QString path = stinger_google_font_cache_path(family);
    return QFileInfo::exists(path) && is_valid_font_file(path);
}

QString stinger_register_font_file(const QString &path)
{
    if (path.trimmed().isEmpty())
        return QString();
    const QString norm = QFileInfo(path).absoluteFilePath();
    {
        std::lock_guard<std::mutex> lk(g_font_mutex);
        auto it = g_registered_fonts.constFind(norm);
        if (it != g_registered_fonts.constEnd())
            return *it;
    }
    if (!QFileInfo::exists(norm) || !is_valid_font_file(norm))
        return QString();

    // QFontDatabase::addApplicationFont should run on the GUI thread when a Qt app exists.
    if (auto *app = QCoreApplication::instance(); app && QThread::currentThread() != app->thread())
        return QString();

    const int id = QFontDatabase::addApplicationFont(norm);
    if (id < 0)
        return QString();
    const QStringList families = QFontDatabase::applicationFontFamilies(id);
    if (families.isEmpty())
        return QString();
    const QString family = families.first();
    {
        std::lock_guard<std::mutex> lk(g_font_mutex);
        g_registered_fonts.insert(norm, family);
    }
    return family;
}

ResolvedBrandFont stinger_resolve_brand_font(const StingerBrandSpec &spec)
{
    const QString fallback = "Segoe UI Variable Display";
    const QString fam = spec.font_family.trimmed();
    const QString src = spec.font_source.trimmed().toLower();

    if (src == "file" && !spec.font_path.trimmed().isEmpty()) {
        const QString loaded = stinger_register_font_file(spec.font_path.trimmed());
        if (!loaded.isEmpty())
            return {loaded, true};
    }
    if (src == "google" && !fam.isEmpty()) {
        if (!spec.font_path.trimmed().isEmpty()) {
            const QString loaded = stinger_register_font_file(spec.font_path.trimmed());
            if (!loaded.isEmpty())
                return {loaded, true};
        }
        const QString cached = stinger_google_font_cache_path(fam);
        if (QFileInfo::exists(cached)) {
            const QString loaded = stinger_register_font_file(cached);
            if (!loaded.isEmpty())
                return {loaded, true};
        }
        if (QFontDatabase::hasFamily(fam))
            return {fam, false};
        return {fallback, false};
    }
    if (!fam.isEmpty())
        return {fam, false};
    return {fallback, false};
}

QVector<GoogleFontEntry> stinger_featured_google_fonts()
{
    QVector<GoogleFontEntry> out;
    out.reserve(static_cast<int>(std::size(kFeatured)));
    int rank = 1;
    for (const auto &f : kFeatured) {
        out.push_back({QString::fromLatin1(f.family), QString::fromLatin1(f.category), f.weight,
                       rank++, true});
    }
    return out;
}

void stinger_fetch_google_catalog_async(
    QObject *receiver, std::function<void(QVector<GoogleFontEntry>, QString)> callback)
{
    if (!receiver || !callback)
        return;

    {
        std::lock_guard<std::mutex> lk(g_catalog_mutex);
        if (!g_memory_catalog.isEmpty()) {
            const QVector<GoogleFontEntry> copy = g_memory_catalog;
            QMetaObject::invokeMethod(
                receiver,
                [cb = std::move(callback), copy]() {
                    cb(copy, QString("%1 Google Fonts ready").arg(copy.size()));
                },
                Qt::QueuedConnection);
            return;
        }
    }

    const QString catalog_path = stinger_font_cache_dir() + "/catalog.json";
    std::thread([receiver, catalog_path, cb = std::move(callback)]() mutable {
        // Fresh 7-day disk cache loads instantaneously.
        const QFileInfo fi(catalog_path);
        if (fi.exists() && fi.lastModified().daysTo(QDateTime::currentDateTime()) < 7) {
            QVector<GoogleFontEntry> cached = read_cached_catalog(catalog_path);
            if (cached.size() >= 100) {
                {
                    std::lock_guard<std::mutex> lk(g_catalog_mutex);
                    g_memory_catalog = cached;
                }
                QMetaObject::invokeMethod(
                    receiver,
                    [cb = std::move(cb), cached]() {
                        cb(cached, QString("%1 Google Fonts ready (cached)").arg(cached.size()));
                    },
                    Qt::QueuedConnection);
                return;
            }
        }

        QString err;
        const QByteArray raw = http_get_bytes("fonts.google.com", "/metadata/fonts",
                                              "OBS-Stinger-Studio/1.3", 16 * 1024 * 1024, &err);
        QVector<GoogleFontEntry> parsed = raw.isEmpty() ? QVector<GoogleFontEntry>{} : parse_google_metadata(raw);
        if (parsed.size() >= 100) {
            write_cached_catalog(catalog_path, parsed);
            {
                std::lock_guard<std::mutex> lk(g_catalog_mutex);
                g_memory_catalog = parsed;
            }
            QMetaObject::invokeMethod(
                receiver,
                [cb = std::move(cb), parsed]() {
                    cb(parsed, QString("%1 Google Fonts loaded live").arg(parsed.size()));
                },
                Qt::QueuedConnection);
            return;
        }

        // Offline fallback: stale cache or curated featured picks + locally cached TTFs.
        QVector<GoogleFontEntry> fallback = read_cached_catalog(catalog_path);
        QString note;
        if (fallback.size() >= 50) {
            note = QString("%1 Google Fonts (offline cache)").arg(fallback.size());
        } else {
            fallback = merge_featured_with_cached_disk();
            note = err.isEmpty() ? "Showing curated fonts (offline)."
                                 : QString("Showing curated fonts — %1").arg(err);
        }
        QMetaObject::invokeMethod(
            receiver, [cb = std::move(cb), fallback, note]() { cb(fallback, note); },
            Qt::QueuedConnection);
    }).detach();
}

void stinger_ensure_google_font_async(
    const QString &family, int best_weight, QObject *receiver,
    std::function<void(QString, QString, QString)> callback)
{
    if (!receiver || !callback)
        return;
    const QString trimmed = family.trimmed();
    if (trimmed.isEmpty()) {
        QMetaObject::invokeMethod(
            receiver, [cb = std::move(callback)]() { cb(QString(), QString(), "Empty font name."); },
            Qt::QueuedConnection);
        return;
    }

    const QString cached = stinger_google_font_cache_path(trimmed);
    if (QFileInfo::exists(cached) && is_valid_font_file(cached)) {
        QMetaObject::invokeMethod(
            receiver,
            [cb = std::move(callback), cached, trimmed]() {
                const QString reg = stinger_register_font_file(cached);
                if (!reg.isEmpty())
                    cb(reg, cached, QString());
                else
                    cb(trimmed, cached, "Cached font could not be loaded.");
            },
            Qt::QueuedConnection);
        return;
    }

    const int weight = std::clamp(best_weight, 100, 900);
    std::thread([trimmed, weight, cached, receiver, cb = std::move(callback)]() mutable {
        const QString encoded = QString::fromUtf8(QUrl::toPercentEncoding(trimmed));
        QString err;
        QByteArray css = http_get_bytes(
            "fonts.googleapis.com",
            QString("/css2?family=%1:wght@%2&display=swap").arg(encoded).arg(weight),
            "Mozilla/4.0", 256 * 1024, &err);
        QString font_url = css.isEmpty() ? QString() : extract_font_url_from_css(css);

        if (font_url.isEmpty()) {
            // Fallback without explicit :wght@ (handles single-weight display fonts cleanly).
            css = http_get_bytes("fonts.googleapis.com",
                                 QString("/css2?family=%1&display=swap").arg(encoded),
                                 "Mozilla/4.0", 256 * 1024, &err);
            font_url = css.isEmpty() ? QString() : extract_font_url_from_css(css);
        }

        if (font_url.isEmpty()) {
            const QString msg = err.isEmpty() ? QString("No downloadable TTF found for %1.").arg(trimmed) : err;
            QMetaObject::invokeMethod(
                receiver, [cb = std::move(cb), msg]() { cb(QString(), QString(), msg); },
                Qt::QueuedConnection);
            return;
        }

        const QUrl url(font_url);
        const QByteArray bytes =
            http_get_bytes(url.host(), url.path(QUrl::FullyEncoded), "OBS-Stinger-Studio/1.3",
                           8 * 1024 * 1024, &err);
        if (bytes.isEmpty() || !has_valid_font_magic(bytes)) {
            const QString msg =
                err.isEmpty() ? QString("Downloaded font file for %1 was invalid.").arg(trimmed) : err;
            QMetaObject::invokeMethod(
                receiver, [cb = std::move(cb), msg]() { cb(QString(), QString(), msg); },
                Qt::QueuedConnection);
            return;
        }

        if (!write_bytes_atomic(cached, bytes)) {
            QMetaObject::invokeMethod(
                receiver,
                [cb = std::move(cb)]() { cb(QString(), QString(), "Could not save font to cache folder."); },
                Qt::QueuedConnection);
            return;
        }

        QMetaObject::invokeMethod(
            receiver,
            [cb = std::move(cb), cached, trimmed]() {
                const QString loaded = stinger_register_font_file(cached);
                if (!loaded.isEmpty())
                    cb(loaded, cached, QString());
                else
                    cb(QString(), QString(), QString("Qt could not load %1.").arg(trimmed));
            },
            Qt::QueuedConnection);
    }).detach();
}

// ------------------------------------------------------------------ Font Picker Dialog

StingerFontDialog::StingerFontDialog(const QString &current_family, const QString &current_source,
                                     const QString &current_path, const QString &preview_text,
                                     QWidget *parent)
    : QDialog(parent),
      m_preview_text(preview_text.trimmed().isEmpty() ? QStringLiteral("LIVE NOW") : preview_text.trimmed()),
      m_selected_family(current_family),
      m_selected_source(current_source.isEmpty() ? QStringLiteral("system") : current_source),
      m_selected_path(current_path)
{
    setWindowTitle("Choose Tagline Font");
    setMinimumSize(580, 560);
    resize(640, 620);

    m_google_entries = stinger_featured_google_fonts();
    m_system_families = QFontDatabase::families();
    m_system_families.sort(Qt::CaseInsensitive);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    // Segmented source bar
    auto *tabs = new QHBoxLayout();
    tabs->setSpacing(4);
    auto *grp = new QButtonGroup(this);
    auto mk_tab = [&](const QString &label, const QString &mode) {
        auto *b = new QPushButton(label);
        b->setObjectName("FontTab");
        b->setCheckable(true);
        b->setAutoDefault(false);
        grp->addButton(b);
        connect(b, &QPushButton::clicked, this, [this, mode]() { set_mode(mode); });
        tabs->addWidget(b, 1);
        return b;
    };
    m_tab_google = mk_tab("Google Fonts (Live)", "google");
    m_tab_system = mk_tab("Windows Fonts", "system");
    m_tab_file = mk_tab("Local File (.ttf / .otf)", "file");
    root->addLayout(tabs);

    // Filter row
    auto *filter_row = new QHBoxLayout();
    filter_row->setSpacing(8);
    m_search = new QLineEdit();
    m_search->setPlaceholderText("Search 1,900+ Google Fonts…");
    m_search->setClearButtonEnabled(true);
    connect(m_search, &QLineEdit::textChanged, this, [this]() { populate_list(); });
    filter_row->addWidget(m_search, 1);

    m_category = new QComboBox();
    m_category->addItems({"All", "Featured Picks", "Display", "Sans Serif", "Monospace", "Serif", "Handwriting"});
    m_category->setFixedWidth(150);
    connect(m_category, &QComboBox::currentIndexChanged, this, [this]() { populate_list(); });
    filter_row->addWidget(m_category);
    root->addLayout(filter_row);

    // Font list
    m_list = new QListWidget();
    m_list->setUniformItemSizes(true);
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int) { on_item_selected(); });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) {
        on_item_selected();
        if (!m_selected_family.isEmpty())
            accept();
    });
    root->addWidget(m_list, 1);

    // Local file panel
    m_file_panel = new QWidget();
    auto *fl = new QHBoxLayout(m_file_panel);
    fl->setContentsMargins(0, 0, 0, 0);
    fl->setSpacing(8);
    m_file_edit = new QLineEdit(current_source == "file" ? current_path : QString());
    m_file_edit->setPlaceholderText("Choose a .ttf or .otf font file…");
    m_file_edit->setReadOnly(true);
    fl->addWidget(m_file_edit, 1);
    auto *browse = new QPushButton("Browse…");
    browse->setAutoDefault(false);
    connect(browse, &QPushButton::clicked, this, &StingerFontDialog::browse_local_file);
    fl->addWidget(browse);
    root->addWidget(m_file_panel);

    // Live preview banner
    m_preview = new QLabel(m_preview_text);
    m_preview->setObjectName("FontPreview");
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setFixedHeight(88);
    root->addWidget(m_preview);

    // Footer
    auto *footer = new QHBoxLayout();
    footer->setSpacing(8);
    m_status = new QLabel("Loading Google Fonts catalog…");
    m_status->setObjectName("FontStatus");
    footer->addWidget(m_status, 1);
    auto *cancel = new QPushButton("Cancel");
    cancel->setAutoDefault(false);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    footer->addWidget(cancel);
    m_use_btn = new QPushButton("Use Font");
    m_use_btn->setObjectName("Primary");
    m_use_btn->setAutoDefault(true);
    m_use_btn->setDefault(true);
    connect(m_use_btn, &QPushButton::clicked, this, &QDialog::accept);
    footer->addWidget(m_use_btn);
    root->addLayout(footer);

    setStyleSheet(R"(
        QDialog { background: #0B0C0E; }
        QWidget { color: #ECEDEF; font-family: "Segoe UI Variable Text", "Segoe UI", sans-serif; font-size: 13px; }
        QPushButton { background: #1B1D21; border: 1px solid rgba(255,255,255,0.11); border-radius: 7px; padding: 6px 13px; font-weight: 500; }
        QPushButton:hover { background: #26292F; }
        QPushButton#FontTab { padding: 7px 10px; color: #A4A7AE; background: #141519; }
        QPushButton#FontTab:checked { background: rgba(60,160,255,0.18); border-color: #3CA0FF; color: #ECEDEF; font-weight: 600; }
        QPushButton#Primary { background: #3CA0FF; color: #06121F; border: 1px solid #3CA0FF; font-weight: 700; padding: 6px 20px; }
        QPushButton#Primary:hover { background: #66B5FF; }
        QPushButton:disabled { color: #5C6068; background: #131417; }
        QLineEdit, QComboBox { background: #1B1D21; border: 1px solid rgba(255,255,255,0.11); border-radius: 7px; padding: 6px 9px; }
        QComboBox QAbstractItemView { background: #1B1D21; border: 1px solid #3A3D44; selection-background-color: #3CA0FF; selection-color: #06121F; }
        QListWidget { background: #111215; border: 1px solid rgba(255,255,255,0.08); border-radius: 8px; padding: 4px; outline: none; }
        QListWidget::item { padding: 7px 10px; border-radius: 5px; }
        QListWidget::item:selected { background: rgba(60,160,255,0.22); color: #FFFFFF; }
        QListWidget::item:hover:!selected { background: #1C1E23; }
        QLabel#FontPreview { background: #14161B; border: 1px solid rgba(255,255,255,0.09); border-radius: 9px; color: #FFFFFF; padding: 8px; }
        QLabel#FontStatus { color: #A4A7AE; font-size: 12px; }
    )");

    const QString initial = (current_source == "system" && !current_family.isEmpty())
                                ? "system"
                                : (current_source == "file" ? "file" : "google");
    set_mode(initial);

    if (!current_family.isEmpty()) {
        StingerBrandSpec spec;
        spec.font_family = current_family;
        spec.font_source = current_source;
        spec.font_path = current_path;
        const ResolvedBrandFont res = stinger_resolve_brand_font(spec);
        update_preview(res.family, res.loaded_from_file);
    } else {
        update_preview("Segoe UI Variable Display", false);
    }

    stinger_fetch_google_catalog_async(this, [this](QVector<GoogleFontEntry> entries, QString note) {
        if (!entries.isEmpty())
            m_google_entries = std::move(entries);
        if (m_mode == "google") {
            populate_list();
            set_status(note, false);
        }
    });
}

void StingerFontDialog::set_mode(const QString &mode)
{
    m_mode = mode;
    m_tab_google->setChecked(mode == "google");
    m_tab_system->setChecked(mode == "system");
    m_tab_file->setChecked(mode == "file");
    m_search->setVisible(mode != "file");
    m_category->setVisible(mode == "google");
    m_list->setVisible(mode != "file");
    m_file_panel->setVisible(mode == "file");

    if (mode == "google") {
        m_search->setPlaceholderText("Search 1,900+ Google Fonts…");
        set_status(QString("%1 Google Fonts ready").arg(m_google_entries.size()));
    } else if (mode == "system") {
        m_search->setPlaceholderText("Search installed Windows fonts…");
        set_status(QString("%1 installed fonts").arg(m_system_families.size()));
    } else {
        set_status("Select a .ttf or .otf file from your computer.");
    }
    populate_list();
}

void StingerFontDialog::populate_list()
{
    m_list->blockSignals(true);
    m_list->clear();
    const QString query = m_search->text().trimmed();
    int select_row = -1;

    if (m_mode == "google") {
        const QString cat = m_category->currentText();
        for (int i = 0; i < m_google_entries.size(); ++i) {
            const auto &e = m_google_entries[i];
            if (cat == "Featured Picks" && !e.featured)
                continue;
            if (cat != "All" && cat != "Featured Picks" &&
                e.category.compare(cat, Qt::CaseInsensitive) != 0)
                continue;
            if (!query.isEmpty() && !e.family.contains(query, Qt::CaseInsensitive))
                continue;
            QString label = e.family;
            if (stinger_is_google_font_cached(e.family))
                label += "   · Cached";
            else if (e.featured)
                label += "   · Featured";
            auto *item = new QListWidgetItem(label, m_list);
            item->setData(Qt::UserRole, i);
            if (m_selected_source == "google" &&
                e.family.compare(m_selected_family, Qt::CaseInsensitive) == 0)
                select_row = m_list->count() - 1;
        }
    } else if (m_mode == "system") {
        for (const QString &fam : m_system_families) {
            if (!query.isEmpty() && !fam.contains(query, Qt::CaseInsensitive))
                continue;
            auto *item = new QListWidgetItem(fam, m_list);
            item->setData(Qt::UserRole, fam);
            if (m_selected_source == "system" &&
                fam.compare(m_selected_family, Qt::CaseInsensitive) == 0)
                select_row = m_list->count() - 1;
        }
    }

    if (select_row >= 0) {
        m_list->setCurrentRow(select_row);
        m_list->scrollToItem(m_list->item(select_row));
    }
    m_list->blockSignals(false);
}

void StingerFontDialog::on_item_selected()
{
    auto *item = m_list->currentItem();
    if (!item)
        return;

    if (m_mode == "system") {
        const QString fam = item->data(Qt::UserRole).toString();
        m_selected_family = fam;
        m_selected_source = "system";
        m_selected_path.clear();
        update_preview(fam, false);
        set_status(QString("System font: %1").arg(fam));
        m_use_btn->setEnabled(true);
        return;
    }

    if (m_mode == "google") {
        bool ok = false;
        const int idx = item->data(Qt::UserRole).toInt(&ok);
        if (!ok || idx < 0 || idx >= m_google_entries.size())
            return;
        const GoogleFontEntry e = m_google_entries[idx];
        const int gen = ++m_download_gen;

        if (stinger_is_google_font_cached(e.family)) {
            const QString cached = stinger_google_font_cache_path(e.family);
            const QString loaded = stinger_register_font_file(cached);
            m_selected_family = e.family;
            m_selected_source = "google";
            m_selected_path = cached;
            update_preview(loaded.isEmpty() ? e.family : loaded, !loaded.isEmpty());
            set_status(QString("%1 ready (cached offline)").arg(e.family));
            m_use_btn->setEnabled(true);
            return;
        }

        m_use_btn->setEnabled(false);
        set_status(QString("Downloading %1 from Google Fonts…").arg(e.family));
        stinger_ensure_google_font_async(
            e.family, e.best_weight, this,
            [this, gen, e](QString resolved, QString cached_path, QString err) {
                if (gen != m_download_gen)
                    return;
                if (!err.isEmpty()) {
                    set_status(err, true);
                    m_use_btn->setEnabled(false);
                    return;
                }
                m_selected_family = e.family;
                m_selected_source = "google";
                m_selected_path = cached_path;
                update_preview(resolved, true);
                set_status(QString("%1 downloaded & cached").arg(e.family));
                m_use_btn->setEnabled(true);
            });
    }
}

void StingerFontDialog::browse_local_file()
{
    const QString path = QFileDialog::getOpenFileName(
        this, "Choose Font File", m_file_edit->text(), "Fonts (*.ttf *.otf);;All files (*.*)");
    if (path.isEmpty())
        return;
    const QString loaded = stinger_register_font_file(path);
    if (loaded.isEmpty()) {
        set_status("Could not load that font file (must be a valid .ttf or .otf).", true);
        return;
    }
    m_file_edit->setText(path);
    m_selected_family = loaded;
    m_selected_source = "file";
    m_selected_path = path;
    update_preview(loaded, true);
    set_status(QString("Loaded: %1").arg(loaded));
    m_use_btn->setEnabled(true);
}

void StingerFontDialog::update_preview(const QString &family, bool from_file)
{
    QFont f(family);
    f.setPixelSize(36);
    if (!from_file)
        f.setWeight(family == "Segoe UI Variable Display" ? QFont::Black : QFont::Bold);
    f.setLetterSpacing(QFont::PercentageSpacing, 104.0);
    m_preview->setFont(f);
    m_preview->setText(m_preview_text);
}

void StingerFontDialog::set_status(const QString &text, bool is_error)
{
    m_status->setText(text);
    m_status->setStyleSheet(is_error ? "color: #FF8A94; font-size: 12px;"
                                     : "color: #A4A7AE; font-size: 12px;");
}
