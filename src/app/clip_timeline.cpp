#include "app/clip_timeline.h"

#include <QDragEnterEvent>
#include <QFileInfo>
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
constexpr int kTimes = 30;     // above everything: the times
constexpr int kLane = 26;      // how high a text is
constexpr int kMusic = 38;
constexpr int kBetween = 9;    // between the rows
constexpr int kMostLanes = 3;  // more texts at the same time lie over each other
constexpr int kGap = 3;        // between two clips, only to look at
constexpr int kHandle = 13;    // how wide the white ends are
}  // namespace

ClipTimeline::ClipTimeline(QWidget* parent) : QWidget(parent) {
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

void ClipTimeline::setContent(const Content& content) {
    content_ = content;
    clips_ = content.clips;
    const int sizes[] = {0, int(clips_.size()), int(content.texts.size()), int(content.music.size())};
    if (chosen_.index >= sizes[int(chosen_.kind)]) chosen_ = {};

    // Texts that are shown at the same time get rows of their own.
    lanes_.fill(0, content.texts.size());
    laneCount_ = content.texts.isEmpty() ? 0 : 1;
    for (int i = 0; i < content.texts.size(); ++i) {
        const auto free = [&](int lane) {
            for (int k = 0; k < i; ++k) {
                const TextItem &a = content.texts[k], &b = content.texts[i];
                if (lanes_[k] == lane && a.at < b.at + b.length - 0.01 && b.at < a.at + a.length - 0.01) return false;
            }
            return true;
        };
        while (lanes_[i] + 1 < kMostLanes && !free(lanes_[i])) ++lanes_[i];
        laneCount_ = std::max(laneCount_, lanes_[i] + 1);
    }
    beats_.clear();
    for (const ProjectMusic& music : content.music) {
        for (const double beat : songs_.value(music.file).sound.beats) {
            if (beat >= music.start && beat <= music.end) beats_ << music.at + beat - music.start;
        }
    }
    setFixedHeight(clipsTop() + kClipHeight + (content.music.isEmpty() ? 0 : kBetween + kMusic) + 66);
    cut_->move(width() / 2 - cut_->width() / 2, height() - 34);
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

void ClipTimeline::setSound(const QString& reel, const Sound& sound) {
    reels_[reel].sound = sound;
    update();
}

void ClipTimeline::setSong(const QString& file, const QString& name, const Sound& sound) {
    songs_[file] = {name, sound.length, {}, sound};
    setContent(content_);  // its beats are known now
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

void ClipTimeline::pick(const Pick& pick) {
    chosen_ = pick;
    update();
}

void ClipTimeline::choose(int index) { pick(index >= 0 && index < clips_.size() ? Pick{Kind::Clip, index} : Pick{}); }
void ClipTimeline::chooseText(int index) { pick(index >= 0 && index < content_.texts.size() ? Pick{Kind::Text, index} : Pick{}); }
void ClipTimeline::chooseMusic(int index) { pick(index >= 0 && index < content_.music.size() ? Pick{Kind::Music, index} : Pick{}); }

double ClipTimeline::length() const {
    double total = 0;
    for (const ProjectClip& clip : clips_) total += clip.length();
    return total;
}

double ClipTimeline::left() const { return width() / 2.0 - position_ * zoom_ + shift_; }

int ClipTimeline::clipsTop() const { return kTimes + (laneCount_ > 0 ? laneCount_ * (kLane + 5) + kBetween - 3 : 4); }

QRectF ClipTimeline::clipArea(int index) const {
    double x = left();
    for (int i = 0; i < index; ++i) x += clips_[i].length() * zoom_;
    return {x, double(clipsTop()), std::max(2.0, clips_[index].length() * zoom_ - kGap), double(kClipHeight)};
}

QRectF ClipTimeline::textArea(int index) const {
    const TextItem& text = content_.texts[index];
    return {left() + text.at * zoom_, double(kTimes + 2 + lanes_[index] * (kLane + 5)), std::max(2.0, text.length * zoom_ - kGap), double(kLane)};
}

QRectF ClipTimeline::musicArea(int index) const {
    const ProjectMusic& music = content_.music[index];
    return {left() + music.at * zoom_, double(clipsTop() + kClipHeight + kBetween), std::max(2.0, music.length() * zoom_ - kGap), double(kMusic)};
}

QRectF ClipTimeline::areaOf(const Pick& pick) const {
    return pick.kind == Kind::Clip ? clipArea(pick.index) : pick.kind == Kind::Text ? textArea(pick.index) : pick.kind == Kind::Music ? musicArea(pick.index) : QRectF();
}

ClipTimeline::Pick ClipTimeline::at(const QPointF& point) const {
    for (int i = int(content_.texts.size()) - 1; i >= 0; --i) {
        if (textArea(i).contains(point)) return {Kind::Text, i};
    }
    for (int i = int(content_.music.size()) - 1; i >= 0; --i) {
        if (musicArea(i).contains(point)) return {Kind::Music, i};
    }
    for (int i = 0; i < clips_.size(); ++i) {
        if (clipArea(i).contains(point)) return {Kind::Clip, i};
    }
    return {};
}

ClipTimeline::Doing ClipTimeline::handleAt(const QPointF& point) const {
    if (chosen_.kind == Kind::None) return Doing::Nothing;
    const QRectF area = areaOf(chosen_).adjusted(0, -4, 0, 4);
    // A little wider than they look, so they are easy to catch. In a short
    // one, leave half of the inside for moving it.
    const double inside = std::min(6.0, area.width() / 4);
    if (point.y() < area.top() || point.y() > area.bottom()) return Doing::Nothing;
    if (point.x() >= area.left() - kHandle - 3 && point.x() <= area.left() + inside) return Doing::TrimmingStart;
    if (point.x() >= area.right() - inside && point.x() <= area.right() + kHandle + 3) return Doing::TrimmingEnd;
    return Doing::Nothing;
}

// Moves a moment to a cut, a beat or the white line, if one is very near.
double ClipTimeline::snapped(double seconds, bool toBeats) const {
    double best = 8 / zoom_, result = seconds;
    const auto offer = [&](double moment) {
        if (std::abs(moment - seconds) < best) {
            best = std::abs(moment - seconds);
            result = moment;
        }
    };
    if (toBeats) {
        for (const double beat : beats_) offer(beat);
        return result;
    }
    double cut = 0;
    offer(0);
    for (const ProjectClip& clip : clips_) offer(cut += clip.length());
    offer(position_);
    return result;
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
    if (reel != reels_.constEnd()) {
        const QRectF strip(area.x(), area.bottom() - 17, area.width(), 17);
        if (clip.loudness() * content_.reelsVolume <= 0) {
            p.fillRect(QRectF(area.x() + 4, area.bottom() - 20, 20, 17), QColor(0, 0, 0, 150));
            theme::icon(theme::Icon::Muted).paint(&p, QRect(int(area.x()) + 6, int(area.bottom()) - 19, 15, 15));
        } else if (!reel->sound.isEmpty()) {
            p.fillRect(strip, QColor(0, 0, 0, 140));
            paintWave(p, strip, reel->sound, clip.start, QColor(0x8f, 0xd0, 0xff), [&](double into) {
                return clip.loudness() * content_.reelsVolume * storylab::fadeAt(into, clip.length(), clip.fadeIn, clip.fadeOut);
            });
        }
    }
    p.restore();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 45), 1));
    p.drawPath(rounded);
}

// Bars that show how loud a sound is. "from" is where it begins in the sound.
void ClipTimeline::paintWave(QPainter& p, const QRectF& area, const Sound& sound, double from, const QColor& colour, const std::function<double(double)>& volume) const {
    for (double x = 2; x < area.width() - 2; x += 4) {
        if (area.x() + x < -4) continue;
        if (area.x() + x > width()) break;
        const double into = x / zoom_;
        const int first = int((from + into) * Sound::kPerSecond), last = std::max(first + 1, int((from + into + 4 / zoom_) * Sound::kPerSecond));
        float highest = 0;
        for (int i = std::max(0, first); i < std::min(last, int(sound.loud.size())); ++i) highest = std::max(highest, sound.loud[i]);
        // Quiet sounds are drawn a little bigger than they are, or they could not be seen.
        const double high = std::max(1.5, std::sqrt(highest * volume(into)) * area.height() * 0.88);
        p.fillRect(QRectF(area.x() + x, area.center().y() - high / 2, 2.2, high), colour);
    }
}

// The white frame with its two ends, around what is chosen.
void ClipTimeline::paintFrame(QPainter& p, const QRectF& area) const {
    QPainterPath outside, inside;
    outside.addRoundedRect(area.adjusted(-kHandle, -4, kHandle, 4), 9, 9);
    inside.addRoundedRect(area.adjusted(1, 0, -1, 0), 4, 4);
    p.fillPath(outside.subtracted(inside), Qt::white);
    p.setPen(QPen(QColor(0x66, 0x68, 0x72), 2, Qt::SolidLine, Qt::RoundCap));
    for (const double x : {area.left() - kHandle / 2.0, area.right() + kHandle / 2.0}) {
        p.drawLine(QPointF(x, area.center().y() - 6), QPointF(x, area.center().y() + 6));
    }
}

void ClipTimeline::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const double middle = width() / 2.0;
    const int kTop = clipsTop();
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

        if (chosen_.kind == Kind::Clip && doing_ != Doing::Moving) paintFrame(p, clipArea(chosen_.index));
    }

    QFont bold = font();
    bold.setPixelSize(12);
    bold.setWeight(QFont::DemiBold);
    for (int i = 0; i < content_.texts.size(); ++i) {
        const QRectF area = textArea(i);
        if (area.right() < 0 || area.left() > width()) continue;
        QLinearGradient colours(area.topLeft(), area.topRight());
        colours.setColorAt(0, QColor(0xd9, 0x54, 0x8c));
        colours.setColorAt(1, QColor(0xb0, 0x4b, 0xb8));
        p.setPen(Qt::NoPen);
        p.setBrush(colours);
        p.drawRoundedRect(area, 6, 6);
        p.setFont(bold);
        p.setPen(Qt::white);
        // The words stay in sight while their beginning is out of it.
        const QRectF words(std::max(area.left(), 0.0) + 10, area.top(), area.right() - std::max(area.left(), 0.0) - 14, area.height());
        QString line = content_.texts[i].words;
        line.replace('\n', ' ');
        if (words.width() > 12) p.drawText(words, Qt::AlignVCenter, p.fontMetrics().elidedText("T  " + line, Qt::ElideRight, int(words.width())));
        if (chosenText() == i) paintFrame(p, area);
    }
    for (int i = 0; i < content_.music.size(); ++i) {
        const QRectF area = musicArea(i);
        if (area.right() < 0 || area.left() > width()) continue;
        const ProjectMusic& music = content_.music[i];
        const auto song = songs_.constFind(music.file);
        QPainterPath rounded;
        rounded.addRoundedRect(area, 7, 7);
        p.save();
        p.setClipPath(rounded);
        p.fillRect(area, QColor(0x19, 0x7a, 0x64));
        // What comes after the end of the video will not be heard.
        const double lasts = std::min(music.length(), length() - music.at);
        if (song != songs_.constEnd() && !song->sound.isEmpty()) {
            paintWave(p, area, song->sound, music.start, QColor(0xb9, 0xff, 0xe2), [&](double into) { return music.volume * storylab::fadeAt(into, lasts, music.fadeIn, music.fadeOut); });
        }
        p.setPen(QPen(QColor(255, 255, 255, 170), 1.3, Qt::DashLine));
        const double stop = area.left() + lasts * zoom_;
        if (music.fadeIn > 0) p.drawLine(QPointF(area.left(), area.bottom()), QPointF(area.left() + music.fadeIn * zoom_, area.top()));
        if (music.fadeOut > 0) p.drawLine(QPointF(stop - music.fadeOut * zoom_, area.top()), QPointF(stop, area.bottom()));
        if (stop < area.right()) p.fillRect(QRectF(stop, area.top(), area.right() - stop, area.height()), QColor(0x15, 0x16, 0x19, 170));
        p.setFont(small);
        const QString name = p.fontMetrics().elidedText("♪ " + QFileInfo(music.file).fileName(), Qt::ElideRight, 180);
        const QRectF label(std::max(area.left(), 0.0) + 8, area.top() + 3, p.fontMetrics().horizontalAdvance(name) + 12, 15);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x0f, 0x4f, 0x42, 210));
        p.drawRoundedRect(label, 4, 4);
        p.setPen(Qt::white);
        p.drawText(label, Qt::AlignCenter, name);
        p.restore();
        if (chosenMusic() == i) paintFrame(p, area);
    }
    // Small dots for the beats, if there is room for them.
    if (!content_.music.isEmpty() && snapping_ && zoom_ > 25) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xff, 0xd9, 0x66));
        for (const double beat : beats_) {
            const double x = left() + beat * zoom_;
            if (x > 0 && x < width() && beat <= length()) p.drawEllipse(QPointF(x, kTop + kClipHeight + kBetween / 2.0 + 0.5), 1.8, 1.8);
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
    p.drawRoundedRect(QRectF(middle - 1, kTimes - 4, 2, height() - kTimes - 32), 1, 1);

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

void ClipTimeline::resizeEvent(QResizeEvent*) { cut_->move(width() / 2 - cut_->width() / 2, height() - 34); }

void ClipTimeline::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || content_.isEmpty()) return;
    pressed_ = mouse_ = event->position();
    pressedPosition_ = position_;
    doing_ = handleAt(pressed_);
    const Pick on = doing_ != Doing::Nothing ? chosen_ : at(pressed_);
    held_ = on.index;
    heldKind_ = on.kind;
    if (on.kind == Kind::Clip) heldClip_ = clips_[held_];
    if (on.kind == Kind::Text) {
        heldAt_ = content_.texts[held_].at;
        heldLength_ = content_.texts[held_].length;
    }
    if (on.kind == Kind::Music) {
        heldAt_ = content_.music[held_].at;
        heldLength_ = content_.music[held_].length();
    }
    if (doing_ != Doing::Nothing) {
        emit trimStarted(held_);
        return;
    }
    doing_ = on.kind != Kind::None ? Doing::Pressing : Doing::Scrolling;
    if (doing_ == Doing::Scrolling) setCursor(Qt::ClosedHandCursor);
}

void ClipTimeline::dragTo(const QPointF& point) {
    mouse_ = point;
    const double by = (point.x() - pressed_.x()) / zoom_;
    const bool clip = heldKind_ == Kind::Clip;
    const auto place = [&](double at, double length, bool fromStart) {
        if (heldKind_ == Kind::Text) emit textPlaced(held_, at, length);
        else emit musicPlaced(held_, at, length, fromStart);
    };
    if (doing_ == Doing::Pressing) {
        if (std::abs(point.x() - pressed_.x()) < 6 && std::abs(point.y() - pressed_.y()) < 8) return;
        setCursor(Qt::ClosedHandCursor);
        if (clip) {
            doing_ = Doing::Moving;
            edge_.start();
        } else {
            doing_ = Doing::Sliding;
            pick({heldKind_, held_});
            emit chose();
            emit trimStarted(held_);
        }
    }
    switch (doing_) {
        case Doing::Scrolling:
            scrollTo(pressedPosition_ - by);
            break;
        case Doing::Moving:
            place_ = placeFor(point.x(), held_);
            break;
        case Doing::Sliding: {
            // Either end may jump to something near.
            const double at = std::max(0.0, heldAt_ + by), start = snapped(at, false), end = snapped(at + heldLength_, false) - heldLength_;
            place(std::max(0.0, std::abs(start - at) > 0 && (end == at || std::abs(start - at) <= std::abs(end - at)) ? start : end), heldLength_, false);
            break;
        }
        case Doing::TrimmingStart:
        case Doing::TrimmingEnd:
            if (!clip) {
                if (doing_ == Doing::TrimmingStart) {
                    const double at = std::clamp(snapped(heldAt_ + by, false), 0.0, heldAt_ + heldLength_ - Edit::kShortest);
                    place(at, heldAt_ + heldLength_ - at, true);
                } else {
                    place(heldAt_, std::max(Edit::kShortest, snapped(heldAt_ + heldLength_ + by, false) - heldAt_), false);
                }
                break;
            }
            {
                // Whichever end moves, what changes in the video is where this clip
                // stops. That moment can jump to a beat.
                double begins = 0;
                for (int i = 0; i < held_; ++i) begins += clips_[i].length();
                const bool atStart = doing_ == Doing::TrimmingStart;
                double lasts = heldClip_.length() + (atStart ? -by : by);
                if (snapping_) lasts = snapped(begins + lasts, true) - begins;
                if (atStart) {
                    emit trimmed(held_, heldClip_.end - lasts, clips_[held_].end);
                    // The end stays where it is on the screen, and the start follows the mouse.
                    shift_ = (clips_[held_].start - heldClip_.start) * zoom_;
                } else {
                    emit trimmed(held_, clips_[held_].start, heldClip_.start + lasts);
                }
            }
            break;
        default:
            break;
    }
    update();
}

void ClipTimeline::mouseMoveEvent(QMouseEvent* event) {
    if (doing_ != Doing::Nothing) {
        dragTo(event->position());
        return;
    }
    setCursor(handleAt(event->position()) != Doing::Nothing        ? Qt::SizeHorCursor
              : at(event->position()).kind != Kind::None           ? Qt::PointingHandCursor
              : content_.isEmpty()                                 ? Qt::ArrowCursor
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
        pick({heldKind_, from});
        emit chose();
    } else if (did == Doing::Moving) {
        emit moved(from, to);
    } else if (did == Doing::TrimmingStart || did == Doing::TrimmingEnd || did == Doing::Sliding) {
        emit trimEnded();
    } else if ((event->position() - pressed_).manhattanLength() < 4) {
        // A click beside everything goes to that moment, and chooses nothing.
        scrollTo((event->position().x() - left()) / zoom_);
        choose(-1);
        emit chose();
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
