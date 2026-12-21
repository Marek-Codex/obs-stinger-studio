#pragma once

#include <QAbstractButton>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QImage>
#include <QSlider>
#include <QString>
#include <QVector>
#include <QWidget>

// Slider that jumps to the click, resets on double-click, and leaves the wheel to the page
// unless it has focus.
class StudioSlider : public QSlider {
    Q_OBJECT
public:
    explicit StudioSlider(QWidget *parent = nullptr);
    void set_default(int value) { m_default = value; }

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;

private:
    int m_default = 0;
};

class StudioCombo : public QComboBox {
    Q_OBJECT
public:
    explicit StudioCombo(QWidget *parent = nullptr);

protected:
    void wheelEvent(QWheelEvent *e) override;
    void paintEvent(QPaintEvent *e) override; // the stylesheet has no way to draw an arrow without a file
};

class StudioCheck : public QCheckBox {
    Q_OBJECT
public:
    explicit StudioCheck(const QString &text, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *e) override;
};

// The big 16:9 picture. Click to play or pause.
class StudioPreview : public QWidget {
    Q_OBJECT
public:
    explicit StudioPreview(QWidget *parent = nullptr);
    void set_frame(const QImage &frame);
    void set_message(const QString &text);
    QSize frame_pixels() const; // size worth rendering at, capped at 720p

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;

private:
    QRect picture_rect() const;
    QImage m_frame;
    QString m_message;
};

// In / Hold / Out track with the sound's waveform. Drag the hold edges or the cut marker to retime,
// anywhere else to scrub.
class StudioTimeline : public QWidget {
    Q_OBJECT
public:
    explicit StudioTimeline(QWidget *parent = nullptr);
    void set_timing(float hold_start, float hold_end, float cut, int duration_ms);
    void set_position(float t);
    void set_waveform(const QVector<float> &peaks);
    QSize sizeHint() const override { return {400, 68}; }

signals:
    void scrubbed(float t);
    void cut_changed(float cut);
    void hold_changed(int ms);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    enum class Grab { None, Scrub, Cut, Hold };
    QRectF track() const;
    double x_of(float t) const;
    float t_of(double x) const;
    Grab grab_at(const QPointF &p) const;
    void drag_to(double x);

    float m_t = 0.0f, m_hold_start = 0.35f, m_hold_end = 0.65f, m_cut = 0.5f;
    int m_duration = 1400;
    QVector<float> m_peaks;
    Grab m_grab = Grab::None;
};

// Thumbnail button used for presets and styles.
class StudioTile : public QAbstractButton {
    Q_OBJECT
public:
    StudioTile(const QString &title, bool large, QWidget *parent = nullptr);
    void set_image(const QImage &image);
    bool has_image() const { return !m_image.isNull(); }
    QSize sizeHint() const override;
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override;

signals:
    void hover_changed(bool inside);

protected:
    void paintEvent(QPaintEvent *e) override;
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    int label_height() const { return m_large ? 26 : 21; }
    QImage m_image;
    bool m_large;
};

// Three-colour palette chip.
class StudioSwatch : public QAbstractButton {
    Q_OBJECT
public:
    StudioSwatch(const QString &name, const QColor &a, const QColor &b, const QColor &c, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {64, 30}; }

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    QColor m_colors[3];
};
