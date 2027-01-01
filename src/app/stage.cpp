#include "app/stage.h"

#include <QAudioDevice>
#include <QMediaDevices>
#include <QPainter>
#include <QUrl>
#include <QVideoFrame>
#include <algorithm>
#include <cmath>

#include "app/theme.h"

namespace {

QUrl urlOf(const storylab::Clip& clip) {
    return clip.file.empty() ? QUrl() : QUrl::fromLocalFile(QString::fromStdString(clip.file.string()));
}

// A player needs a moment to get going. So the next one starts this much before
// its clip does, and is right on time when it is shown.
constexpr double kRunUp = 0.25;

double runUp(const storylab::Clip& clip) { return std::min(kRunUp, clip.start); }

// Makes a picture very soft. It is small, so this takes almost no time.
QImage softened(const QImage& picture) {
    QImage image = picture.scaled(64, 64, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
    const int width = image.width(), height = image.height(), reach = 4;
    QImage other = image;
    for (int pass = 0; pass < 6; ++pass) {
        const bool across = pass % 2 == 0;
        for (int y = 0; y < height; ++y) {
            QRgb* const to = reinterpret_cast<QRgb*>(other.scanLine(y));
            for (int x = 0; x < width; ++x) {
                int r = 0, g = 0, b = 0;
                for (int d = -reach; d <= reach; ++d) {
                    const QRgb c = across ? reinterpret_cast<const QRgb*>(image.constScanLine(y))[std::clamp(x + d, 0, width - 1)]
                                          : reinterpret_cast<const QRgb*>(image.constScanLine(std::clamp(y + d, 0, height - 1)))[x];
                    r += qRed(c);
                    g += qGreen(c);
                    b += qBlue(c);
                }
                to[x] = qRgb(r / (2 * reach + 1), g / (2 * reach + 1), b / (2 * reach + 1));
            }
        }
        image.swap(other);
    }
    return image;
}

// A clip that goes on exactly where the one before it stopped, as after a split.
bool goesOn(const storylab::Clip& first, const storylab::Clip& second) {
    return first.file == second.file && std::abs(first.end - second.start) < 0.001;
}

}  // namespace

Stage::Stage(QWidget* parent) : QWidget(parent) {
    setMinimumSize(120, 200);
    for (int i = 0; i < 2; ++i) {
        Slot& slot = slots_[i];
        slot.player = new QMediaPlayer(this);
        slot.sound = new QAudioOutput(this);
        slot.sink = new QVideoSink(this);
        // Without speakers, some versions of Qt crash when they play sound.
        if (!QMediaDevices::defaultAudioOutput().isNull()) slot.player->setAudioOutput(slot.sound);
        slot.player->setVideoSink(slot.sink);
        connect(slot.sink, &QVideoSink::videoFrameChanged, this, [this, i](const QVideoFrame& frame) {
            if (!frame.isValid()) return;
            Slot& slot = slots_[i];
            // Frames from before the jump say nothing about where we are going.
            if (slot.wanted >= 0) return;
            const QImage picture = frame.toImage();
            if (picture.isNull()) return;
            if (frame.startTime() >= 0) {
                slot.seen = frame.startTime() / 1e6;
                slot.since.start();
            }
            if (i == 1 - active_ && early_ && measuring_ && slot.seen >= 0) {
                // Learn how long it takes on this computer.
                const double went = slot.seen - clips_[index_ + 1].start + runUp(clips_[index_ + 1]);
                if (went > 0.02) {
                    latency_ = std::clamp(0.3 * latency_ + 0.7 * (sinceEarly_.elapsed() / 1000.0 - went), 0.0, 0.3);
                    measuring_ = false;
                }
            }
            if (i != active_) {
                slot.picture = picture;
                return;
            }
            // It may still be in its run-up, which nobody should see.
            if (playing_ && index_ >= 0 && frame.startTime() >= 0 && frame.startTime() / 1e6 < clips_[index_].start - 0.02) return;
            slot.picture = picture;
            // Never show what comes after the end of the clip.
            if (playing_ && index_ >= 0 && frame.startTime() > 0 && frame.startTime() / 1e6 >= clips_[index_].end - 0.005) {
                follow();
                return;
            }
            shown_ = picture;
            update();
        });
        connect(slot.player, &QMediaPlayer::mediaStatusChanged, this, [this, i](QMediaPlayer::MediaStatus status) {
            Slot& slot = slots_[i];
            if (slot.wanted >= 0 && (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia)) goTo(slot, slot.wanted);
        });
    }
    timer_.setInterval(12);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, &Stage::follow);
}

double Stage::startOf(int index) const {
    double start = 0;
    for (int i = 0; i < index; ++i) start += clips_[i].end - clips_[i].start;
    return start;
}

double Stage::length() const { return startOf(int(clips_.size())); }

void Stage::setClips(const QVector<storylab::Clip>& clips) {
    stop();
    clips_ = clips;
    for (Slot& slot : slots_) slot.clip = -1;
    if (clips_.isEmpty()) {
        for (Slot& slot : slots_) {
            slot.player->stop();
            slot.player->setSource({});
            slot.picture = QImage();
            slot.wanted = -1;
        }
        index_ = -1;
        shown_ = QImage();
        position_ = 0;
        update();
        emit positionChanged(0);
        return;
    }
    seek(position_);
}

// Where a player is. Some only say so ten times a second, which is too coarse to
// stop in time, but every picture comes with its exact time.
double Stage::clock(const Slot& slot) {
    const double said = slot.player->position() / 1000.0;
    if (slot.seen < 0 || std::abs(slot.seen - said) > 0.4) return said;
    return slot.seen + std::min<qint64>(slot.since.elapsed(), 60) / 1000.0;
}

void Stage::goTo(Slot& slot, qint64 ms) {
    slot.seen = -1;
    const qint64 length = slot.player->duration();
    if (length <= 0) {
        slot.wanted = ms;
        return;
    }
    slot.wanted = -1;
    slot.player->setPosition(std::clamp<qint64>(ms, 0, std::max<qint64>(0, length - 1)));
}

void Stage::load(Slot& slot, const storylab::Clip& clip, double second) {
    const QUrl url = urlOf(clip);
    // A hair after the start of the frame, so that rounding never gives the one before.
    const qint64 ms = qint64(std::lround(second * 1000)) + 2;
    if (slot.player->source() != url) {
        slot.player->stop();
        slot.picture = QImage();
        slot.wanted = ms;
        slot.player->setSource(url);
    }
    if (slot.player->playbackState() != QMediaPlayer::PausedState) slot.player->pause();
    goTo(slot, ms);
}

void Stage::show(int index, double inside) {
    const storylab::Clip& clip = clips_[index];
    const QUrl url = urlOf(clip);
    if (slots_[active_].player->source() != url && slots_[1 - active_].player->source() == url) {
        slots_[active_].player->pause();
        active_ = 1 - active_;
    }
    index_ = index;
    fit_ = clip.fit;
    load(slots_[active_], clip, clip.start + inside);
    slots_[active_].clip = index;
    slots_[active_].sound->setMuted(false);
    update();
}

void Stage::seek(double seconds) {
    if (clips_.isEmpty()) return;
    const bool wasPlaying = playing_;
    stop();
    position_ = std::clamp(seconds, 0.0, length());
    int index = 0;
    double inside = position_;
    while (index + 1 < clips_.size() && inside >= clips_[index].end - clips_[index].start - 1e-6) {
        inside -= clips_[index].end - clips_[index].start;
        ++index;
    }
    // At the very end, show the last picture instead of nothing.
    inside = std::clamp(inside, 0.0, std::max(0.0, clips_[index].end - clips_[index].start - 1.0 / storylab::kExportRate));
    show(index, inside);
    emit positionChanged(position_);
    if (wasPlaying) togglePlay();
}

void Stage::peek(const storylab::Clip& clip, double second) {
    stop();
    fit_ = clip.fit;
    load(slots_[active_], clip, second);
}

// Gets the other player ready for the next clip.
void Stage::prepareNext() {
    int next = index_ + 1;
    while (next < clips_.size() && goesOn(clips_[next - 1], clips_[next])) ++next;
    if (next >= clips_.size()) return;
    Slot& other = slots_[1 - active_];
    if (other.clip == next) return;
    load(other, clips_[next], clips_[next].start - runUp(clips_[next]));
    other.clip = next;
}

void Stage::startNextEarly(double remaining) {
    Slot& other = slots_[1 - active_];
    if (early_) return;
    const int next = index_ + 1;
    if (next >= clips_.size() || other.clip != next || other.wanted >= 0 || clips_[next].file.empty()) return;
    if (remaining > runUp(clips_[next]) + latency_) return;
    other.sound->setMuted(true);
    other.player->play();
    early_ = measuring_ = true;
    sinceEarly_.start();
}

void Stage::togglePlay() {
    if (playing_) {
        pause();
        return;
    }
    if (clips_.isEmpty()) return;
    if (position_ >= length() - 0.05) seek(0);
    playing_ = true;
    slots_[active_].player->play();
    prepareNext();
    timer_.start();
    emit playingChanged(true);
}

void Stage::stop() {
    if (!playing_) return;
    playing_ = false;
    timer_.stop();
    if (early_) {
        slots_[1 - active_].player->pause();
        slots_[1 - active_].clip = -1;
        early_ = false;
    }
    slots_[active_].player->pause();
    emit playingChanged(false);
}

void Stage::pause() {
    if (!playing_) return;
    stop();
    // Stand on exactly the frame that the timeline shows.
    seek(position_);
}

// Runs all the time while playing: moves the line, and goes to the next clip in time.
void Stage::follow() {
    if (!playing_ || index_ < 0) return;
    Slot& slot = slots_[active_];
    // A clip that is missing has nothing to show, so go on.
    const bool missing = clips_[index_].file.empty() || slot.player->mediaStatus() == QMediaPlayer::InvalidMedia;
    if (slot.wanted >= 0 && !missing) return;  // still loading
    const double now = clock(slot);
    const bool ended = missing || slot.player->mediaStatus() == QMediaPlayer::EndOfMedia;
    if (now < clips_[index_].end - 0.012 && !ended) {
        // The player can report a slightly older time at first.
        position_ = std::max(position_, startOf(index_) + std::clamp(now - clips_[index_].start, 0.0, clips_[index_].end - clips_[index_].start));
        startNextEarly(clips_[index_].end - now);
        emit positionChanged(position_);
        return;
    }
    const int next = index_ + 1;
    if (next >= clips_.size()) {
        stop();
        position_ = length();
        emit positionChanged(position_);
        return;
    }
    position_ = startOf(next);
    if (goesOn(clips_[index_], clips_[next]) && !ended) {
        index_ = next;
        slot.clip = next;
        fit_ = clips_[next].fit;
    } else {
        slot.player->pause();
        slot.clip = -1;
        active_ = 1 - active_;
        index_ = next;
        fit_ = clips_[next].fit;
        Slot& fresh = slots_[active_];
        if (fresh.clip != next) {
            load(fresh, clips_[next], clips_[next].start);
            fresh.clip = next;
        }
        // Without a run-up its first picture is ready. With one, the right
        // picture arrives by itself in a moment.
        const bool there = !early_ || clock(fresh) >= clips_[next].start - 0.02;
        if (there && !fresh.picture.isNull() && fresh.wanted < 0) shown_ = fresh.picture;
        if (!early_ && runUp(clips_[next]) > 0) goTo(fresh, qint64(std::lround(clips_[next].start * 1000)) + 2);
        fresh.sound->setMuted(false);
        fresh.player->play();
        early_ = false;
    }
    prepareNext();
    update();
    emit positionChanged(position_);
}

void Stage::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
    const QSizeF size = QSizeF(storylab::kExportWidth, storylab::kExportHeight).scaled(this->size(), Qt::KeepAspectRatio);
    const QRectF frame((width() - size.width()) / 2, (height() - size.height()) / 2, size.width(), size.height());
    p.fillRect(frame, Qt::black);
    if (shown_.isNull()) {
        p.setPen(theme::kQuiet);
        if (clips_.isEmpty()) p.drawText(frame, Qt::AlignCenter | Qt::TextWordWrap, "Your video\nwill appear here");
        return;
    }
    p.setClipRect(frame);
    const auto placed = [&](Qt::AspectRatioMode mode) {
        const QSizeF s = QSizeF(shown_.size()).scaled(frame.size(), mode);
        return QRectF(frame.center().x() - s.width() / 2, frame.center().y() - s.height() / 2, s.width(), s.height());
    };
    const QRectF whole = placed(Qt::KeepAspectRatio);
    if (fit_ == storylab::Fit::Fill) {
        p.drawImage(placed(Qt::KeepAspectRatioByExpanding), shown_);
        return;
    }
    if (whole.width() < frame.width() - 1 || whole.height() < frame.height() - 1) {
        p.drawImage(placed(Qt::KeepAspectRatioByExpanding), softened(shown_));
        p.fillRect(frame, QColor(0, 0, 0, 22));
    }
    p.drawImage(whole, shown_);
}
