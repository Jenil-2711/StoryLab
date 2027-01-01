#include "app/clip_timeline.h"

#include <QDragEnterEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "app/theme.h"

namespace {
constexpr int kTop = 34;       // above the clips: the times
constexpr int kGap = 3;        // between two clips, only to look at
constexpr int kHandle = 13;    // how wide the white ends are
}  // namespace

ClipTimeline::ClipTimeline(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(kTop + kClipHeight + 72);
    setMouseTracking(true);
    setAcceptDrops(true);
    cut_ = new QPushButton(this);
    cut_->setObjectName("tool");
    cut_->setIcon(theme::icon(theme::Icon::Scissors));
    cut_->setIconSize({20, 20});
    cut_->setFixedSize(34, 30);
    cut_->setToolTip("Split here (S)");
    cut_->setAccessibleName("Split the clip here");
    cut_->setFocusPolicy(Qt::TabFocus);
    connect(cut_, &QPushButton::clicked, this, &ClipTimeline::cutPressed);
    edge_.setInterval(16);
    connect(&edge_, &QTimer::timeout, this, [this] {
        const int near = 46;
        const double by = mouse_.x() < near ? mouse_.x() - near : mouse_.x() > width() - near ? mouse_.x() - width() + near : 0;
        if (by == 0) return;
        scrollTo(position_ + by * 0.25 / zoom_);
        place_ = placeFor(mouse_.x(), held_);
    });
}

void ClipTimeline::setClips(const QVector<ProjectClip>& clips) {
    clips_ = clips;
    if (chosen_ >= clips_.size()) chosen_ = -1;
    position_ = std::clamp(position_, 0.0, length());
    cut_->setVisible(!clips_.isEmpty());
    update();
}

void ClipTimeline::setReel(const QString& reel, const QString& name, double length) {
    reels_[reel].name = name;
    reels_[reel].length = length;
    update();
}

void ClipTimeline::setPictures(const QString& reel, const QVector<QImage>& pictures) {
    reels_[reel].pictures = pictures;
    update();
}

void ClipTimeline::setPosition(double seconds) {
    if (doing_ != Doing::Nothing && doing_ != Doing::Pressing) return;
    position_ = seconds;
    update();
}

void ClipTimeline::setZoom(double pixelsPerSecond) {
    zoom_ = pixelsPerSecond;
    update();
}

void ClipTimeline::choose(int index) {
    chosen_ = index >= 0 && index < clips_.size() ? index : -1;
    update();
}

double ClipTimeline::length() const {
    double total = 0;
    for (const ProjectClip& clip : clips_) total += clip.length();
    return total;
}

double ClipTimeline::left() const { return width() / 2.0 - position_ * zoom_ + shift_; }

QRectF ClipTimeline::clipArea(int index) const {
    double x = left();
    for (int i = 0; i < index; ++i) x += clips_[i].length() * zoom_;
    return {x, double(kTop), std::max(2.0, clips_[index].length() * zoom_ - kGap), double(kClipHeight)};
}

int ClipTimeline::clipAt(const QPointF& point) const {
    for (int i = 0; i < clips_.size(); ++i) {
        if (clipArea(i).contains(point)) return i;
    }
    return -1;
}

ClipTimeline::Doing ClipTimeline::handleAt(const QPointF& point) const {
    if (chosen_ < 0) return Doing::Nothing;
    const QRectF area = clipArea(chosen_).adjusted(0, -4, 0, 4);
    // A little wider than they look, so they are easy to catch. In a short
    // clip, leave half of the inside for moving it.
    const double inside = std::min(6.0, area.width() / 4);
    if (point.y() < area.top() || point.y() > area.bottom()) return Doing::Nothing;
    if (point.x() >= area.left() - kHandle - 3 && point.x() <= area.left() + inside) return Doing::TrimmingStart;
    if (point.x() >= area.right() - inside && point.x() <= area.right() + kHandle + 3) return Doing::TrimmingEnd;
    return Doing::Nothing;
}

int ClipTimeline::placeFor(double x, int without) const {
    double start = left();
    int place = 0;
    for (int i = 0; i < clips_.size(); ++i) {
        if (i == without) continue;
        const double size = clips_[i].length() * zoom_;
        if (x < start + size / 2) break;
        start += size;
        ++place;
    }
    return place;
}

void ClipTimeline::scrollTo(double seconds) {
    position_ = std::clamp(seconds, 0.0, length());
    emit scrolled(position_);
    update();
}

void ClipTimeline::paintClip(QPainter& p, const ProjectClip& clip, const QRectF& area) const {
    QPainterPath rounded;
    rounded.addRoundedRect(area, 7, 7);
    p.save();
    p.setClipPath(rounded, Qt::IntersectClip);
    p.fillRect(area, theme::kRaised);
    const auto reel = reels_.constFind(clip.reel);
    if (reel == reels_.constEnd()) {
        p.setPen(QColor(0xff, 0x8a, 0x80));
        p.drawText(area.adjusted(10, 0, -6, 0), Qt::AlignVCenter, "This reel is missing");
    } else if (!reel->pictures.isEmpty()) {
        const QImage& first = reel->pictures.first();
        const double tile = std::max(8.0, double(first.width()) * kClipHeight / first.height());
        for (double x = 0; x < area.width(); x += tile) {
            if (area.x() + x + tile < 0 || area.x() + x > width()) continue;
            const int which = int((clip.start + x / zoom_) * kPicturesPerSecond);
            p.drawImage(QRectF(area.x() + x, area.y(), tile + 0.5, kClipHeight), reel->pictures[std::clamp(which, 0, int(reel->pictures.size()) - 1)]);
        }
    }
    p.restore();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 45), 1));
    p.drawPath(rounded);
}

void ClipTimeline::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const double middle = width() / 2.0;
    QFont small = font();
    small.setPixelSize(10);

    if (clips_.isEmpty()) {
        const QRectF area(middle, kTop, width() - middle + 10, kClipHeight);
        p.setPen(QPen(place_ >= 0 ? theme::kAccent : theme::kBorder, place_ >= 0 ? 2 : 1, Qt::DashLine));
        p.setBrush(theme::kPanel);
        p.drawRoundedRect(area, 7, 7);
        p.setPen(theme::kQuiet);
        p.drawText(area.adjusted(16, 0, 0, 0), Qt::AlignVCenter, "Drag a reel here, or press + on it");
    } else {
        const double gap = zoom_ >= 45 ? 1 : zoom_ >= 22 ? 2 : zoom_ >= 9 ? 5 : 10, start = left();
        p.setFont(small);
        for (double t = 0; t <= length() + 0.01; t += gap) {
            const double x = start + t * zoom_;
            if (x < -40 || x > width() + 40) continue;
            p.setPen(theme::kQuiet);
            p.drawText(QRectF(x - 30, 6, 60, 14), Qt::AlignHCenter, QString("%1:%2").arg(int(t) / 60).arg(int(t) % 60, 2, 10, QChar('0')));
        }

        if (doing_ == Doing::Moving) {
            // The others make room where it would land.
            double x = start;
            int seat = 0;
            const double room = heldClip_.length() * zoom_;
            const auto showRoom = [&] {
                p.setPen(QPen(theme::kAccent, 2, Qt::DashLine));
                p.setBrush(QColor(0x1f, 0x7a, 0xff, 34));
                p.drawRoundedRect(QRectF(x + 1, kTop + 1, std::max(2.0, room - kGap - 2), kClipHeight - 2), 7, 7);
                x += room;
            };
            for (int i = 0; i < clips_.size(); ++i) {
                if (i == held_) continue;
                if (seat++ == place_) showRoom();
                const double size = clips_[i].length() * zoom_;
                paintClip(p, clips_[i], {x, double(kTop), std::max(2.0, size - kGap), double(kClipHeight)});
                x += size;
            }
            if (place_ >= seat) showRoom();
        } else {
            for (int i = 0; i < clips_.size(); ++i) {
                const QRectF area = clipArea(i);
                if (area.right() >= 0 && area.left() <= width()) paintClip(p, clips_[i], area);
            }
        }

        if (chosen_ >= 0 && doing_ != Doing::Moving) {
            const QRectF area = clipArea(chosen_);
            QPainterPath outside, inside;
            outside.addRoundedRect(area.adjusted(-kHandle, -4, kHandle, 4), 9, 9);
            inside.addRoundedRect(area.adjusted(1, 0, -1, 0), 4, 4);
            p.fillPath(outside.subtracted(inside), Qt::white);
            p.setPen(QPen(QColor(0x66, 0x68, 0x72), 2, Qt::SolidLine, Qt::RoundCap));
            for (const double x : {area.left() - kHandle / 2.0, area.right() + kHandle / 2.0}) {
                p.drawLine(QPointF(x, area.center().y() - 7), QPointF(x, area.center().y() + 7));
            }
            if (area.right() < 20 || area.left() > width() - 20) p.setOpacity(0);  // its name goes with it
            p.setFont(small);
            p.setPen(theme::kQuiet);
            const QString name = reels_.contains(clips_[chosen_].reel) ? reels_[clips_[chosen_].reel].name : "Missing";
            const QString text = QString("%1 · %2 s").arg(name).arg(clips_[chosen_].length(), 0, 'f', 1);
            const double x = std::clamp(area.left(), 10.0, std::max(10.0, area.right() - 60));
            p.drawText(QRectF(x, area.bottom() + 9, 400, 14), Qt::AlignLeft, text);
            p.setOpacity(1);
        }
    }

    // While a reel from the list is held over the timeline, show where it goes.
    if (doing_ == Doing::Nothing && place_ >= 0 && !clips_.isEmpty()) {
        double x = left();
        for (int i = 0; i < place_ && i < clips_.size(); ++i) x += clips_[i].length() * zoom_;
        p.setPen(Qt::NoPen);
        p.setBrush(theme::kAccent);
        p.drawRoundedRect(QRectF(x - kGap / 2.0 - 2, kTop - 6, 4, kClipHeight + 12), 2, 2);
    }

    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawRoundedRect(QRectF(middle - 1, kTop - 10, 2, kClipHeight + 46), 1, 1);

    if (doing_ == Doing::Moving) {
        const QRectF area(mouse_.x() - (pressed_.x() - clipArea(held_).x()), kTop - 18, std::max(2.0, heldClip_.length() * zoom_ - kGap), kClipHeight);
        QRectF floating = area;
        // A long clip is held by where it was caught, and never lost from sight.
        if (!floating.contains(QPointF(mouse_.x(), floating.center().y()))) floating.moveLeft(mouse_.x() - floating.width() / 2);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 110));
        p.drawRoundedRect(floating.translated(0, 7).adjusted(-4, -2, 4, 6), 10, 10);
        p.setOpacity(0.95);
        paintClip(p, heldClip_, floating);
        p.setOpacity(1);
        p.setPen(QPen(theme::kAccent, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(floating, 7, 7);
    }
}

void ClipTimeline::resizeEvent(QResizeEvent*) { cut_->move(width() / 2 - cut_->width() / 2, kTop + kClipHeight + 38); }

void ClipTimeline::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || clips_.isEmpty()) return;
    pressed_ = mouse_ = event->position();
    pressedPosition_ = position_;
    doing_ = handleAt(pressed_);
    if (doing_ != Doing::Nothing) {
        held_ = chosen_;
        heldClip_ = clips_[held_];
        emit trimStarted(held_);
        return;
    }
    held_ = clipAt(pressed_);
    doing_ = held_ >= 0 ? Doing::Pressing : Doing::Scrolling;
    if (doing_ == Doing::Scrolling) setCursor(Qt::ClosedHandCursor);
}

void ClipTimeline::dragTo(const QPointF& point) {
    mouse_ = point;
    const double by = (point.x() - pressed_.x()) / zoom_;
    switch (doing_) {
        case Doing::Scrolling:
            scrollTo(pressedPosition_ - by);
            break;
        case Doing::Pressing:
            if (std::abs(point.x() - pressed_.x()) < 6 && std::abs(point.y() - pressed_.y()) < 8) break;
            doing_ = Doing::Moving;
            heldClip_ = clips_[held_];
            setCursor(Qt::ClosedHandCursor);
            edge_.start();
            [[fallthrough]];
        case Doing::Moving:
            place_ = placeFor(point.x(), held_);
            break;
        case Doing::TrimmingStart:
            emit trimmed(held_, heldClip_.start + by, clips_[held_].end);
            // The end stays where it is on the screen, and the start follows the mouse.
            shift_ = (clips_[held_].start - heldClip_.start) * zoom_;
            break;
        case Doing::TrimmingEnd:
            emit trimmed(held_, clips_[held_].start, heldClip_.end + by);
            break;
        case Doing::Nothing:
            break;
    }
    update();
}

void ClipTimeline::mouseMoveEvent(QMouseEvent* event) {
    if (doing_ != Doing::Nothing) {
        dragTo(event->position());
        return;
    }
    setCursor(handleAt(event->position()) != Doing::Nothing ? Qt::SizeHorCursor
              : clipAt(event->position()) >= 0              ? Qt::PointingHandCursor
              : clips_.isEmpty()                            ? Qt::ArrowCursor
                                                            : Qt::OpenHandCursor);
}

void ClipTimeline::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || doing_ == Doing::Nothing) return;
    dragTo(event->position());
    const Doing did = doing_;
    const int from = held_, to = place_;
    doing_ = Doing::Nothing;
    held_ = place_ = -1;
    shift_ = 0;
    edge_.stop();
    setCursor(Qt::ArrowCursor);
    if (did == Doing::Pressing) {
        choose(from);
        emit chose(from);
    } else if (did == Doing::Moving) {
        emit moved(from, to);
    } else if (did == Doing::TrimmingStart || did == Doing::TrimmingEnd) {
        emit trimEnded();
    } else if ((event->position() - pressed_).manhattanLength() < 4) {
        // A click beside the clips goes to that moment, and chooses nothing.
        scrollTo((event->position().x() - left()) / zoom_);
        choose(-1);
        emit chose(-1);
    }
    update();
}

void ClipTimeline::wheelEvent(QWheelEvent* event) {
    if (clips_.isEmpty() || doing_ != Doing::Nothing) return;
    const QPoint pixels = event->pixelDelta().isNull() ? event->angleDelta() / 4 : event->pixelDelta();
    scrollTo(position_ - (std::abs(pixels.x()) > std::abs(pixels.y()) ? pixels.x() : pixels.y()) / zoom_);
}

void ClipTimeline::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasFormat(kReelMime)) event->acceptProposedAction();
}

void ClipTimeline::dragMoveEvent(QDragMoveEvent* event) {
    place_ = placeFor(event->position().x(), -1);
    event->acceptProposedAction();
    update();
}

void ClipTimeline::dragLeaveEvent(QDragLeaveEvent*) {
    place_ = -1;
    update();
}

void ClipTimeline::dropEvent(QDropEvent* event) {
    const int place = placeFor(event->position().x(), -1);
    place_ = -1;
    event->acceptProposedAction();
    emit reelDropped(QString::fromUtf8(event->mimeData()->data(kReelMime)), place);
    update();
}
