#pragma once

#include <QDialog>
#include <QString>
#include <QVector>

#include <functional>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

struct GoogleFontEntry {
    QString family;
    QString category;
    int best_weight = 700;
    int popularity = 9999;
    bool featured = false;
};

struct StingerBrandSpec {
    QString logo_path;
    QString tagline;
    QString font_family;
    QString font_source; // "system" | "google" | "file"
    QString font_path;
    QString tagline_style; // "chrome" | "solid_white" | "accent" | "accent_gradient" | "custom"
    QString tagline_color; // "#RRGGBB"
    QString accent_color;  // "#RRGGBB"
    double tagline_spacing = 104.0;
};

struct ResolvedBrandFont {
    QString family;
    bool loaded_from_file = false;
};

/// Returns (and creates) `%APPDATA%\obs-stinger-studio\fonts`.
QString stinger_font_cache_dir();

/// Returns the expected local cache path for a Google Font family name.
QString stinger_google_font_cache_path(const QString &family);

/// True if a valid `.ttf`/`.otf` font is already cached locally for this Google Font.
bool stinger_is_google_font_cached(const QString &family);

/// Registers a `.ttf`/`.otf` file with `QFontDatabase` (thread-safe cache) and returns its Qt family name.
QString stinger_register_font_file(const QString &path);

/// Resolves the best Qt font family for the given brand spec, never returning empty.
ResolvedBrandFont stinger_resolve_brand_font(const StingerBrandSpec &spec);

/// Returns curated streamer/cyberpunk/esports Google Fonts (always available offline).
QVector<GoogleFontEntry> stinger_featured_google_fonts();

/// Fetches the live Google Fonts catalog (1,900+ families) via Windows WinHTTP, with 7-day disk cache.
void stinger_fetch_google_catalog_async(
    QObject *receiver, std::function<void(QVector<GoogleFontEntry> entries, QString note)> callback);

/// Downloads (if uncached) and registers a Google Font `.ttf` via WinHTTP.
void stinger_ensure_google_font_async(
    const QString &family, int best_weight, QObject *receiver,
    std::function<void(QString resolved_family, QString cached_path, QString error)> callback);

/// Plexus Forge "Smoke" font picker supporting Live Google Fonts, Windows System Fonts, and Local Files.
class StingerFontDialog : public QDialog {
    Q_OBJECT
public:
    StingerFontDialog(const QString &current_family, const QString &current_source,
                      const QString &current_path, const QString &preview_text,
                      QWidget *parent = nullptr);

    QString selected_family() const { return m_selected_family; }
    QString selected_source() const { return m_selected_source; }
    QString selected_path() const { return m_selected_path; }

private:
    void set_mode(const QString &mode);
    void populate_list();
    void on_item_selected();
    void browse_local_file();
    void update_preview(const QString &family, bool from_file);
    void set_status(const QString &text, bool is_error = false);

    QString m_mode = "google";
    QString m_preview_text;
    QString m_selected_family;
    QString m_selected_source = "system";
    QString m_selected_path;
    int m_download_gen = 0;

    QVector<GoogleFontEntry> m_google_entries;
    QStringList m_system_families;

    QPushButton *m_tab_google = nullptr;
    QPushButton *m_tab_system = nullptr;
    QPushButton *m_tab_file = nullptr;
    QLineEdit *m_search = nullptr;
    QComboBox *m_category = nullptr;
    QListWidget *m_list = nullptr;
    QWidget *m_file_panel = nullptr;
    QLineEdit *m_file_edit = nullptr;
    QLabel *m_preview = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_use_btn = nullptr;
};
