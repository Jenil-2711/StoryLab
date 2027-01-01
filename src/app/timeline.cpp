#include "app/timeline.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "app/theme.h"

namespace {
constexpr int kRulerHeight = 26;
}

Timeline::Timeline(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(kRulerHeight + kStripHeight + 26);
    setCursor(Qt::OpenHandCursor);
}

void Timeline::setPictures(const QVector<QImage>& pictures) {
    pictures_ = pictures;
    update();
}

void Timeline::setDuration(double seconds) {
    duration_ = seconds;
    update();
}

void Timeline::setPosition(double seconds) {
    if (dragging_) return;
    position_ = seconds;
    update();
}

void Timeline::setZoom(double pixelsPerSecond) {
    zoom_ = pixelsPerSecond;
    update();
}

void Timeline::moveTo(double seconds) {
    position_ = std::clamp(seconds, 0.0, duration_);
    emit dragged(position_);
    update();
}

void Timeline::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const double middle = width() / 2.0;
    const double start = middle - position_ * zoom_, length = duration_ * zoom_;
    const QRectF strip(start, kRulerHeight, length, kStripHeight);

    if (duration_ <= 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(theme::kPanel);
        p.drawRect(QRectF(middle, kRulerHeight, width() - middle, kStripHeight));
        p.setPen(theme::kQuiet);
        p.drawText(QRectF(middle + 14, kRulerHeight, 400, kStripHeight), Qt::AlignVCenter, "Your reel will appear here");
    } else {
        // Times above the strip, spaced so that they never touch.
        const double gap = zoom_ >= 60 ? 1 : zoom_ >= 30 ? 2 : 5;
        QFont small = font();
        small.setPixelSize(10);
        p.setFont(small);
        for (double t = 0; t <= duration_; t += gap) {
            const double x = start + t * zoom_;
            if (x < -40 || x > width() + 40) continue;
            p.setPen(theme::kQuiet);
            p.drawText(QRectF(x - 30, 4, 60, 14), Qt::AlignHCenter,
                       QString("%1:%2").arg(int(t) / 60).arg(int(t) % 60, 2, 10, QChar('0')));
            p.setPen(QColor(0x4a, 0x4d, 0x57));
            p.drawPoint(QPointF(x + gap * zoom_ / 2, 11));
        }

        QPainterPath rounded;
        rounded.addRoundedRect(strip, 6, 6);
        p.save();
        p.setClipPath(rounded);
        p.fillRect(strip, theme::kRaised);
        if (!pictures_.isEmpty()) {
            const double tile = double(pictures_.first().width()) * kStripHeight / pictures_.first().height();
            for (double x = 0; x < length; x += tile) {
                if (start + x + tile < 0 || start + x > width()) continue;
                const int which = std::clamp(int(x / zoom_ * kPicturesPerSecond), 0, int(pictures_.size()) - 1);
                p.drawImage(QRectF(start + x, kRulerHeight, tile + 0.5, kStripHeight), pictures_[which]);
            }
        }
        p.restore();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 255, 255, 40), 1));
        p.drawPath(rounded);
    }

    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawRoundedRect(QRectF(middle - 1, kRulerHeight - 6, 2, kStripHeight + 12), 1, 1);
}

void Timeline::mousePressEvent(QMouseEvent* event) {
    if (duration_ <= 0) return;
    dragging_ = true;
    grabbedAt_ = event->position().x();
    grabbedPosition_ = position_;
    setCursor(Qt::ClosedHandCursor);
}

void Timeline::mouseMoveEvent(QMouseEvent* event) {
    if (dragging_) moveTo(grabbedPosition_ - (event->position().x() - grabbedAt_) / zoom_);
}

void Timeline::mouseReleaseEvent(QMouseEvent*) {
    dragging_ = false;
    setCursor(Qt::OpenHandCursor);
}

void Timeline::wheelEvent(QWheelEvent* event) {
    if (duration_ <= 0) return;
    const QPoint pixels = event->pixelDelta().isNull() ? event->angleDelta() / 4 : event->pixelDelta();
    const int by = std::abs(pixels.x()) > std::abs(pixels.y()) ? pixels.x() : pixels.y();
    moveTo(position_ - by / zoom_);
}
