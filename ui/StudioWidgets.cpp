#include "StudioWidgets.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QStyleOptionButton>
#include <QStyleOptionSlider>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {

const QColor kAccent("#3CA0FF");
const QColor kAmber("#F0B35A");
const QColor kText("#ECEDEF");
const QColor kMuted("#9A9EA6");
const QColor kPanel("#17181C");

QFont ui_font(int px, int weight = QFont::Normal)
{
    QFont f("Segoe UI");
    f.setPixelSize(px);
    f.setWeight(static_cast<QFont::Weight>(weight));
    return f;
}

} // namespace

// ---- slider / combo

StudioSlider::StudioSlider(QWidget *parent) : QSlider(Qt::Horizontal, parent)
{
    setFocusPolicy(Qt::StrongFocus);
}

void StudioSlider::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        QStyleOptionSlider opt;
        initStyleOption(&opt);
        const QRect handle = style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderHandle, this);
        if (!handle.adjusted(-2, -4, 2, 4).contains(e->position().toPoint())) {
            const int span = width() - handle.width();
            setValue(QStyle::sliderValueFromPosition(minimum(), maximum(),
                                                     static_cast<int>(e->position().x()) - handle.width() / 2, span));
        }
    }
    QSlider::mousePressEvent(e);
}

void StudioSlider::mouseDoubleClickEvent(QMouseEvent *e)
{
    setSliderDown(false);
    setValue(m_default);
    e->accept();
}

void StudioSlider::wheelEvent(QWheelEvent *e)
{
    if (hasFocus())
        QSlider::wheelEvent(e);
    else
        e->ignore();
}

StudioCombo::StudioCombo(QWidget *parent) : QComboBox(parent)
{
    setFocusPolicy(Qt::StrongFocus);
}

void StudioCombo::wheelEvent(QWheelEvent *e)
{
    if (hasFocus())
        QComboBox::wheelEvent(e);
    else
        e->ignore();
}

void StudioCombo::paintEvent(QPaintEvent *e)
{
    QComboBox::paintEvent(e);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(isEnabled() ? kMuted : QColor("#4A4D54"), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QPointF c(width() - 15, height() / 2.0 + 1);
    p.drawPolyline(QPolygonF({{c.x() - 4, c.y() - 2.5}, {c.x(), c.y() + 1.5}, {c.x() + 4, c.y() - 2.5}}));
}

StudioCheck::StudioCheck(const QString &text, QWidget *parent) : QCheckBox(text, parent)
{
    setFocusPolicy(Qt::TabFocus); // keep Space free for play/pause after a click
}

void StudioCheck::paintEvent(QPaintEvent *e)
{
    QCheckBox::paintEvent(e);
    if (!isChecked())
        return;
    QStyleOptionButton opt;
    initStyleOption(&opt);
    const QRectF r = style()->subElementRect(QStyle::SE_CheckBoxIndicator, &opt, this);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#06121F"), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPolyline(QPolygonF({{r.left() + r.width() * 0.26, r.top() + r.height() * 0.52},
                              {r.left() + r.width() * 0.44, r.top() + r.height() * 0.70},
                              {r.left() + r.width() * 0.75, r.top() + r.height() * 0.32}}));
}

// ---- preview

StudioPreview::StudioPreview(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(480, 270);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setCursor(Qt::PointingHandCursor);
    setAccessibleName("Transition preview");
}

QRect StudioPreview::picture_rect() const
{
    const int w = std::min(width(), height() * 16 / 9);
    const int h = w * 9 / 16;
    return {(width() - w) / 2, (height() - h) / 2, w, h};
}

QSize StudioPreview::frame_pixels() const
{
    const int w = static_cast<int>(picture_rect().width() * devicePixelRatioF());
    const int units = std::clamp(w / 16, 30, 80); // exact 16:9 steps, 480x270 to 1280x720
    return {units * 16, units * 9};
}

void StudioPreview::set_frame(const QImage &frame)
{
    if (frame.isNull())
        return;
    m_frame = frame;
    update();
}

void StudioPreview::set_message(const QString &text)
{
    if (m_message == text)
        return;
    m_message = text;
    update();
}

void StudioPreview::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRect r = picture_rect();
    QPainterPath clip;
    clip.addRoundedRect(r, 8, 8);
    p.setClipPath(clip);
    p.fillRect(r, QColor("#050608"));
    if (!m_frame.isNull())
        p.drawImage(r, m_frame);
    if (!m_message.isEmpty()) {
        p.fillRect(r, QColor(5, 6, 8, 170));
        p.setPen(kText);
        p.setFont(ui_font(14, QFont::DemiBold));
        p.drawText(r, Qt::AlignCenter, m_message);
    }
    p.setClipping(false);
    p.setPen(QPen(QColor(255, 255, 255, 26), 1));
    p.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
}

void StudioPreview::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton)
        emit clicked();
}

// ---- timeline

StudioTimeline::StudioTimeline(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAccessibleName("Timeline");
    setToolTip("Drag to scrub. Drag the hold edges or the cut marker to change the timing.");
}

QRectF StudioTimeline::track() const { return QRectF(8, 22, width() - 16, 38); }
double StudioTimeline::x_of(float t) const { return track().left() + track().width() * t; }
float StudioTimeline::t_of(double x) const
{
    return static_cast<float>(std::clamp((x - track().left()) / std::max(1.0, track().width()), 0.0, 1.0));
}

void StudioTimeline::set_timing(float hold_start, float hold_end, float cut, int duration_ms)
{
    m_hold_start = hold_start;
    m_hold_end = hold_end;
    m_cut = cut;
    m_duration = duration_ms;
    update();
}

void StudioTimeline::set_position(float t)
{
    m_t = t;
    update();
}

void StudioTimeline::set_waveform(const QVector<float> &peaks)
{
    m_peaks = peaks;
    update();
}

void StudioTimeline::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = track();
    const double hs = x_of(m_hold_start), he = x_of(m_hold_end), cut = x_of(m_cut), pos = x_of(m_t);

    QPainterPath clip;
    clip.addRoundedRect(r, 6, 6);
    p.save();
    p.setClipPath(clip);
    p.fillRect(r, kPanel);
    p.fillRect(QRectF(hs, r.top(), he - hs, r.height()), QColor(60, 160, 255, 46));
    if (!m_peaks.isEmpty()) {
        const double step = r.width() / m_peaks.size();
        for (int i = 0; i < m_peaks.size(); i++) {
            const double x = r.left() + (i + 0.5) * step;
            const double h = std::max(1.0, m_peaks[i] * (r.height() - 10));
            p.setPen(QPen(x <= pos ? QColor(120, 190, 255, 210) : QColor(255, 255, 255, 62), std::max(1.0, step * 0.6)));
            p.drawLine(QPointF(x, r.center().y() - h / 2), QPointF(x, r.center().y() + h / 2));
        }
    }
    p.restore();

    // Hold edges
    for (double x : {hs, he}) {
        p.setPen(Qt::NoPen);
        p.setBrush(kAccent);
        p.drawRoundedRect(QRectF(x - 2, r.top() + 8, 4, r.height() - 16), 2, 2);
    }

    // Cut marker
    p.setPen(QPen(kAmber, 2));
    p.drawLine(QPointF(cut, r.top()), QPointF(cut, r.bottom()));
    p.setPen(Qt::NoPen);
    p.setBrush(kAmber);
    p.drawPolygon(QPolygonF({{cut - 5, r.top() - 5}, {cut + 5, r.top() - 5}, {cut, r.top() + 3}}));

    // Labels
    p.setFont(ui_font(11, QFont::DemiBold));
    auto label = [&](double x0, double x1, const QString &name, float span, bool active) {
        const QString text = QString("%1  %2 ms").arg(name).arg(static_cast<int>(std::round(span * m_duration)));
        const bool full = QFontMetrics(p.font()).horizontalAdvance(text) < x1 - x0 - 4;
        p.setPen(active ? kText : kMuted);
        p.drawText(QRectF(x0, 0, x1 - x0, 16), Qt::AlignCenter, full ? text : name);
    };
    label(r.left(), hs, "In", m_hold_start, m_t < m_hold_start);
    if (he - hs > 24)
        label(hs, he, "Hold", m_hold_end - m_hold_start, m_t >= m_hold_start && m_t <= m_hold_end);
    label(he, r.right(), "Out", 1.0f - m_hold_end, m_t > m_hold_end);

    // Playhead
    p.setPen(QPen(Qt::white, 2));
    p.drawLine(QPointF(pos, r.top() - 2), QPointF(pos, r.bottom() + 3));
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(QPointF(pos, r.bottom() + 3), 4, 4);

    if (hasFocus()) {
        p.setPen(QPen(QColor(60, 160, 255, 150), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(-1.5, -1.5, 1.5, 1.5), 7, 7);
    }
}

StudioTimeline::Grab StudioTimeline::grab_at(const QPointF &p) const
{
    // The marker's flag sits above the track so it stays reachable when the hold is short.
    if (std::abs(p.x() - x_of(m_cut)) < 7 && p.y() < track().top() + 6)
        return Grab::Cut;
    if (p.y() >= track().top() && std::min(std::abs(p.x() - x_of(m_hold_start)), std::abs(p.x() - x_of(m_hold_end))) < 6)
        return Grab::Hold;
    return Grab::Scrub;
}

void StudioTimeline::drag_to(double x)
{
    const float t = t_of(x);
    if (m_grab == Grab::Scrub) {
        emit scrubbed(t);
    } else if (m_grab == Grab::Cut) {
        emit cut_changed(std::clamp(std::round(t * 100.0f) / 100.0f, 0.25f, 0.75f));
    } else if (m_grab == Grab::Hold) {
        const int ms = static_cast<int>(std::round(2.0f * std::abs(t - m_cut) * m_duration / 10.0f)) * 10;
        emit hold_changed(std::clamp(ms, 0, 1000));
    }
}

void StudioTimeline::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton)
        return;
    m_grab = grab_at(e->position());
    if (m_grab == Grab::Scrub)
        drag_to(e->position().x());
}

void StudioTimeline::mouseMoveEvent(QMouseEvent *e)
{
    if (m_grab != Grab::None) {
        drag_to(e->position().x());
        return;
    }
    setCursor(grab_at(e->position()) == Grab::Scrub ? Qt::ArrowCursor : Qt::SizeHorCursor);
}

void StudioTimeline::mouseReleaseEvent(QMouseEvent *) { m_grab = Grab::None; }

void StudioTimeline::keyPressEvent(QKeyEvent *e)
{
    const float step = 1000.0f / 60.0f / std::max(1, m_duration); // one frame at 60 fps
    switch (e->key()) {
    case Qt::Key_Left: emit scrubbed(std::max(0.0f, m_t - step)); break;
    case Qt::Key_Right: emit scrubbed(std::min(1.0f, m_t + step)); break;
    case Qt::Key_Home: emit scrubbed(0.0f); break;
    case Qt::Key_End: emit scrubbed(1.0f); break;
    default: QWidget::keyPressEvent(e);
    }
}

// ---- tiles

StudioTile::StudioTile(const QString &title, bool large, QWidget *parent) : QAbstractButton(parent), m_large(large)
{
    setText(title);
    setCheckable(true);
    setAccessibleName(title);
    setFocusPolicy(Qt::TabFocus);
    setCursor(Qt::PointingHandCursor);
    QSizePolicy sp(QSizePolicy::Expanding, QSizePolicy::Preferred);
    sp.setHeightForWidth(true);
    setSizePolicy(sp);
}

QSize StudioTile::sizeHint() const { return {m_large ? 180 : 90, heightForWidth(m_large ? 180 : 90)}; }
int StudioTile::heightForWidth(int w) const { return w * 9 / 16 + label_height(); }

void StudioTile::set_image(const QImage &image)
{
    if (image.isNull())
        return;
    m_image = image;
    update();
}

void StudioTile::enterEvent(QEnterEvent *)
{
    emit hover_changed(true);
    update();
}

void StudioTile::leaveEvent(QEvent *)
{
    emit hover_changed(false);
    update();
}

void StudioTile::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRectF pic(1, 1, width() - 2, height() - label_height() - 2);
    QPainterPath clip;
    clip.addRoundedRect(pic, 6, 6);
    p.save();
    p.setClipPath(clip);
    if (m_image.isNull()) {
        p.fillRect(pic, kPanel);
    } else {
        p.drawImage(pic, m_image);
    }
    p.restore();
    const bool hot = underMouse() || hasFocus();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(isChecked() ? kAccent : QColor(255, 255, 255, hot ? 110 : 28), isChecked() ? 2 : 1));
    p.drawRoundedRect(pic, 6, 6);
    p.setPen(isChecked() || hot ? kText : kMuted);
    p.setFont(ui_font(m_large ? 13 : 11, isChecked() ? QFont::DemiBold : QFont::Normal));
    const QRect tr(2, height() - label_height(), width() - 4, label_height());
    p.drawText(tr, Qt::AlignVCenter | (m_large ? Qt::AlignLeft : Qt::AlignHCenter),
               p.fontMetrics().elidedText(text(), Qt::ElideRight, tr.width()));
}

// ---- palette chip

StudioSwatch::StudioSwatch(const QString &name, const QColor &a, const QColor &b, const QColor &c, QWidget *parent)
    : QAbstractButton(parent), m_colors{a, b, c}
{
    setText(name);
    setToolTip(name);
    setAccessibleName(name + " palette");
    setFocusPolicy(Qt::TabFocus);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void StudioSwatch::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    QPainterPath clip;
    clip.addRoundedRect(r, 6, 6);
    p.save();
    p.setClipPath(clip);
    p.fillRect(r, m_colors[0]);
    p.fillRect(QRectF(r.left() + r.width() * 0.32, r.top(), r.width(), r.height()), m_colors[1]);
    p.fillRect(QRectF(r.left() + r.width() * 0.60, r.top(), r.width(), r.height()), m_colors[2]);
    p.restore();
    p.setPen(QPen(QColor(255, 255, 255, underMouse() || hasFocus() ? 160 : 44), 1));
    p.drawRoundedRect(r, 6, 6);
}
