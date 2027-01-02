#include "app/stage.h"

#include <QAudioDevice>
#include <QMediaDevices>
#include <QMouseEvent>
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
    setMouseTracking(true);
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
    const auto sameFilm = [](const storylab::Clip& a, const storylab::Clip& b) { return a.file == b.file && a.start == b.start && a.end == b.end; };
    if (!clips.isEmpty() && clips.size() == clips_.size() && std::equal(clips.begin(), clips.end(), clips_.begin(), sameFilm)) {
        clips_ = clips;
        if (index_ >= 0) fit_ = clips_[index_].fit;
        setLoudness();
        update();
        return;
    }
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
    setLoudness();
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
    // Get the songs ready, so that they start together with the picture.
    for (Song& song : songs_) {
        const double into = position_ - song.music.at;
        if (into >= 0 && into < song.music.end - song.music.start) {
            song.player->pause();
            song.player->setPosition(qint64((song.music.start + into) * 1000));
        }
    }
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
    followSongs();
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
    stopSongs();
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
        setLoudness();
        followSongs();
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
    setLoudness();
    followSongs();
    update();
    emit positionChanged(position_);
}

// ---------------------------------------------------------------- sound

// The same volume and fades as in the finished video.
void Stage::setLoudness() {
    if (index_ < 0) return;
    const storylab::Clip& clip = clips_[index_];
    const double into = position_ - startOf(index_);
    slots_[active_].sound->setVolume(float(std::clamp(clip.volume * storylab::fadeAt(into, clip.end - clip.start, clip.fadeIn, clip.fadeOut), 0.0, 1.0)));
}

void Stage::setMusic(const QVector<storylab::Music>& music) {
    while (songs_.size() > music.size()) {
        songs_.last().player->deleteLater();
        songs_.last().sound->deleteLater();
        songs_.removeLast();
    }
    while (songs_.size() < music.size()) {
        Song song;
        song.player = new QMediaPlayer(this);
        song.sound = new QAudioOutput(this);
        if (!QMediaDevices::defaultAudioOutput().isNull()) song.player->setAudioOutput(song.sound);
        songs_ << song;
    }
    for (int i = 0; i < music.size(); ++i) {
        Song& song = songs_[i];
        song.music = music[i];
        const QUrl url = QUrl::fromLocalFile(QString::fromStdString(music[i].file.string()));
        if (song.player->source() != url) song.player->setSource(url);
        song.checked.invalidate();
    }
    if (playing_) followSongs();
}

// Starts and stops the songs at their moments, and keeps them in step.
void Stage::followSongs() {
    for (Song& song : songs_) {
        const double into = position_ - song.music.at, lasts = std::min(song.music.end - song.music.start, length() - song.music.at);
        if (into < 0 || into >= lasts) {
            if (song.running) song.player->pause();
            song.running = false;
            continue;
        }
        song.sound->setVolume(float(std::clamp(song.music.volume * storylab::fadeAt(into, lasts, song.music.fadeIn, song.music.fadeOut), 0.0, 1.0)));
        const double wanted = song.music.start + into;
        const bool ready = song.player->duration() > 0;
        if (!song.running) {
            if (!ready) continue;
            if (std::abs(song.player->position() / 1000.0 - wanted) > 0.05) song.player->setPosition(qint64(wanted * 1000));
            song.player->play();
            song.running = true;
            song.checked.start();
        } else if (!song.checked.isValid() || song.checked.elapsed() > 700) {
            // Players say where they are only now and then, so small differences mean nothing.
            if (std::abs(song.player->position() / 1000.0 - wanted) > 0.25) song.player->setPosition(qint64(wanted * 1000));
            song.checked.start();
        }
    }
}

void Stage::stopSongs() {
    for (Song& song : songs_) {
        song.player->pause();
        song.running = false;
    }
}

// ---------------------------------------------------------------- texts

void Stage::setTexts(const QVector<TextItem>& texts) {
    texts_.resize(texts.size());
    for (int i = 0; i < texts.size(); ++i) {
        Art& art = texts_[i];
        // When only its place or time is another, the picture can stay.
        TextItem same = texts[i];
        same.at = art.text.at;
        same.length = art.text.length;
        same.fadeIn = art.text.fadeIn;
        same.fadeOut = art.text.fadeOut;
        if (art.picture.isNull() || !(same == art.text)) art.picture = text_art::draw(texts[i], &art.area);
        art.text = texts[i];
    }
    if (chosen_ >= texts_.size()) chosen_ = -1;
    update();
}

void Stage::chooseText(int index) {
    chosen_ = index >= 0 && index < texts_.size() ? index : -1;
    update();
}

QRectF Stage::frame() const {
    const QSizeF size = QSizeF(storylab::kExportWidth, storylab::kExportHeight).scaled(this->size(), Qt::KeepAspectRatio);
    return {(width() - size.width()) / 2, (height() - size.height()) / 2, size.width(), size.height()};
}

QRectF Stage::textArea(int index) const {
    const QRectF all = frame();
    const double scale = all.width() / storylab::kExportWidth;
    const QRectF& area = texts_[index].area;
    return {all.x() + area.x() * scale, all.y() + area.y() * scale, area.width() * scale, area.height() * scale};
}

// A little outside of the words, and never so small that the corners touch.
QRectF Stage::handles() const {
    QRectF area = textArea(chosen_).adjusted(-5, -3, 5, 3);
    const double wider = std::max(0.0, 44 - area.width()) / 2, higher = std::max(0.0, 26 - area.height()) / 2;
    return area.adjusted(-wider, -higher, wider, higher);
}

int Stage::textAt(const QPointF& point) const {
    for (int i = int(texts_.size()) - 1; i >= 0; --i) {
        const double into = position_ - texts_[i].text.at;
        if (into >= 0 && into < texts_[i].text.length && textArea(i).adjusted(-4, -4, 4, 4).contains(point)) return i;
    }
    return -1;
}

int Stage::cornerAt(const QPointF& point) const {
    if (chosen_ < 0) return -1;
    const double into = position_ - texts_[chosen_].text.at;
    if (into < 0 || into >= texts_[chosen_].text.length) return -1;
    const QRectF area = handles();
    const QPointF corners[] = {area.topLeft(), area.topRight(), area.bottomRight(), area.bottomLeft()};
    for (int i = 0; i < 4; ++i) {
        if (QLineF(corners[i], point).length() < 9) return i;
    }
    return -1;
}

void Stage::paintTexts(QPainter& p, const QRectF& all) {
    for (int i = 0; i < texts_.size(); ++i) {
        const TextItem& text = texts_[i].text;
        const double into = position_ - text.at;
        if (into < 0 || into >= text.length) continue;
        double there = storylab::fadeAt(into, text.length, text.fadeIn, text.fadeOut);
        // One that is being worked on never fades away completely.
        if (i == chosen_ && !playing_) there = std::max(there, 0.35);
        p.setOpacity(there);
        p.drawImage(textArea(i), texts_[i].picture);
    }
    p.setOpacity(1);
    if (chosen_ < 0 || playing_) return;
    const double into = position_ - texts_[chosen_].text.at;
    if (into < 0 || into >= texts_[chosen_].text.length) return;
    if (doing_ == Doing::Moving) {
        p.setPen(QPen(theme::kAccent, 1.5));
        if (centredX_) p.drawLine(QPointF(all.center().x(), all.top()), QPointF(all.center().x(), all.bottom()));
        if (centredY_) p.drawLine(QPointF(all.left(), all.center().y()), QPointF(all.right(), all.center().y()));
    }
    p.setClipping(false);
    const QRectF area = handles();
    p.setPen(QPen(Qt::white, 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(area, 3, 3);
    p.setPen(QPen(QColor(0, 0, 0, 90), 1));
    p.setBrush(Qt::white);
    for (const QPointF& corner : {area.topLeft(), area.topRight(), area.bottomLeft(), area.bottomRight()}) p.drawEllipse(corner, 4.5, 4.5);
}

void Stage::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) return;
    pressed_ = event->position();
    grabbed_ = false;
    doing_ = Doing::Nothing;
    if (!playing_ && cornerAt(pressed_) >= 0) {
        doing_ = Doing::Sizing;
    } else if (const int text = textAt(pressed_); text >= 0) {
        if (playing_) pause();
        if (text != chosen_) {
            chosen_ = text;
            emit textChosen(text);
        }
        doing_ = Doing::Moving;
    } else if (chosen_ >= 0) {
        chosen_ = -1;
        emit textChosen(-1);
    } else {
        togglePlay();
    }
    if (doing_ != Doing::Nothing) held_ = texts_[chosen_].text;
    update();
}

void Stage::mouseMoveEvent(QMouseEvent* event) {
    const QPointF point = event->position();
    if (doing_ == Doing::Nothing) {
        const int corner = playing_ ? -1 : cornerAt(point);
        setCursor(corner >= 0 ? (corner % 2 ? Qt::SizeBDiagCursor : Qt::SizeFDiagCursor) : textAt(point) >= 0 ? Qt::SizeAllCursor : Qt::ArrowCursor);
        return;
    }
    if (!grabbed_) {
        if ((point - pressed_).manhattanLength() < 4) return;
        grabbed_ = true;
        emit textGrabbed();
    }
    const QRectF all = frame();
    if (doing_ == Doing::Moving) {
        double x = held_.x + (point.x() - pressed_.x()) / all.width(), y = held_.y + (point.y() - pressed_.y()) / all.height();
        // It likes the middle.
        centredX_ = std::abs(x - 0.5) < 0.015;
        centredY_ = std::abs(y - 0.5) < 0.01;
        if (centredX_) x = 0.5;
        if (centredY_) y = 0.5;
        emit textMoved(chosen_, std::clamp(x, 0.0, 1.0), std::clamp(y, 0.0, 1.0));
    } else {
        const QPointF middle(all.x() + held_.x * all.width(), all.y() + held_.y * all.height());
        const double before = std::max(8.0, QLineF(middle, pressed_).length());
        emit textSized(chosen_, std::clamp(int(std::lround(held_.size * QLineF(middle, point).length() / before)), 20, 400));
    }
}

void Stage::mouseReleaseEvent(QMouseEvent*) {
    const bool did = grabbed_;
    doing_ = Doing::Nothing;
    grabbed_ = centredX_ = centredY_ = false;
    if (did) emit textReleased();
    update();
}

void Stage::mouseDoubleClickEvent(QMouseEvent* event) {
    if (const int text = textAt(event->position()); text >= 0) emit textEditWanted(text);
}

void Stage::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
    const QRectF frame = this->frame();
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
        paintTexts(p, frame);
        return;
    }
    if (whole.width() < frame.width() - 1 || whole.height() < frame.height() - 1) {
        p.drawImage(placed(Qt::KeepAspectRatioByExpanding), softened(shown_));
        p.fillRect(frame, QColor(0, 0, 0, 22));
    }
    p.drawImage(whole, shown_);
    paintTexts(p, frame);
}
