#include "app/player.h"

#include <QAudioDevice>
#include <QMediaDevices>
#include <QMouseEvent>
#include <QPainter>
#include <QUrl>
#include <QVideoFrame>
#include <algorithm>

#include "app/theme.h"

Player::Player(QWidget* parent) : QWidget(parent) {
    setMinimumSize(200, 200);
    for (int i = 0; i < 2; ++i) {
        Version& version = versions_[i];
        version.player = new QMediaPlayer(this);
        version.sound = new QAudioOutput(this);
        version.sink = new QVideoSink(this);
        // Without speakers, some versions of Qt crash when they play sound.
        if (!QMediaDevices::defaultAudioOutput().isNull()) version.player->setAudioOutput(version.sound);
        version.player->setVideoSink(version.sink);
        connect(version.sink, &QVideoSink::videoFrameChanged, this, [this, i](const QVideoFrame& frame) {
            if (!frame.isValid()) return;
            const QImage picture = frame.toImage();
            if (picture.isNull()) return;
            versions_[i].picture = picture;
            if (i == shown_) update();
        });
        connect(version.player, &QMediaPlayer::positionChanged, this, [this, i](qint64 ms) {
            if (i == shown_) emit positionChanged(ms / 1000.0);
        });
        connect(version.player, &QMediaPlayer::durationChanged, this, [this, i](qint64 ms) {
            if (i == shown_) emit durationChanged(ms / 1000.0);
        });
        connect(version.player, &QMediaPlayer::mediaStatusChanged, this, [this, i](QMediaPlayer::MediaStatus status) {
            const bool ready = status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia;
            if (ready && versions_[i].startAt >= 0) goTo(versions_[i], versions_[i].startAt);
        });
        connect(version.player, &QMediaPlayer::playbackStateChanged, this, [this, i] {
            if (i == shown_) emit playingChanged(isPlaying());
        });
    }
}

// Goes there now, or as soon as the video is ready. Stays just before the end,
// because the clean reel is shorter than the original.
void Player::goTo(Version& version, qint64 ms) {
    const qint64 length = version.player->duration();
    version.startAt = length > 0 ? -1 : ms;
    if (length > 0) version.player->setPosition(std::clamp<qint64>(ms, 0, std::max<qint64>(0, length - 40)));
}

void Player::open(const QString& original, const QString& clean) {
    const QString files[2] = {original, clean};
    for (int i = 0; i < 2; ++i) {
        Version& version = versions_[i];
        const QUrl url = files[i].isEmpty() ? QUrl() : QUrl::fromLocalFile(files[i]);
        if (version.player->source() == url) continue;
        // A new clean copy of the same reel goes on where the old one was.
        const bool same = i == 1 && !url.isEmpty() && !version.player->source().isEmpty();
        version.startAt = same ? version.player->position() : -1;
        version.player->stop();
        version.picture = QImage();
        version.player->setSource(url);
        if (!url.isEmpty()) version.player->pause();  // shows the first picture
    }
    if (clean.isEmpty()) shown_ = 0;
    emit durationChanged(duration());
    emit positionChanged(position());
    update();
}

void Player::close() { open({}, {}); }

void Player::showClean(bool clean) {
    const int next = clean && !versions_[1].player->source().isEmpty() ? 1 : 0;
    if (next == shown_) return;
    const bool playing = isPlaying();
    const qint64 at = versions_[shown_].player->position();
    versions_[shown_].player->pause();
    shown_ = next;
    QMediaPlayer* player = versions_[next].player;
    goTo(versions_[next], at);
    if (playing) player->play();
    emit durationChanged(duration());
    emit positionChanged(position());
    emit playingChanged(isPlaying());
    update();
}

bool Player::isPlaying() const { return versions_[shown_].player->playbackState() == QMediaPlayer::PlayingState; }

void Player::togglePlay() {
    QMediaPlayer* player = versions_[shown_].player;
    if (player->source().isEmpty()) return;
    if (isPlaying()) {
        player->pause();
        return;
    }
    if (player->duration() > 0 && player->position() >= player->duration() - 60) player->setPosition(0);
    player->play();
}

void Player::pause() { versions_[shown_].player->pause(); }

void Player::step(int frames) {
    pause();
    seek(position() + frames / 30.0);
}

double Player::position() const { return versions_[shown_].player->position() / 1000.0; }

double Player::duration() const { return versions_[shown_].player->duration() / 1000.0; }

void Player::seek(double seconds) {
    QMediaPlayer* player = versions_[shown_].player;
    if (player->source().isEmpty()) return;
    if (player->playbackState() == QMediaPlayer::StoppedState) player->pause();
    player->setPosition(std::clamp<qint64>(qint64(seconds * 1000), 0, std::max<qint64>(0, player->duration() - 1)));
}

void Player::setMarks(const std::vector<storylab::Mark>& marks) {
    marks_ = marks;
    update();
}

void Player::setDrawing(bool drawing) {
    drawing_ = drawing;
    dragging_ = false;
    setCursor(drawing ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

QRectF Player::pictureArea() const {
    const QImage& picture = versions_[shown_].picture;
    if (picture.isNull()) return {};
    const QSizeF size = QSizeF(picture.size()).scaled(this->size(), Qt::KeepAspectRatio);
    return {QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size};
}

void Player::paintEvent(QPaintEvent*) {
    const QImage& picture = versions_[shown_].picture;
    if (picture.isNull()) return;
    QPainter p(this);
    p.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
    const QRectF area = pictureArea();
    p.drawImage(area, picture);

    const auto box = [&](const QRectF& rect, bool now) {
        QColor line = theme::kAccent, fill = theme::kAccent;
        line.setAlpha(now ? 255 : 90);
        fill.setAlpha(now ? 60 : 15);
        p.setPen(QPen(line, 2, now ? Qt::SolidLine : Qt::DashLine));
        p.setBrush(fill);
        p.drawRect(rect);
    };
    // The clean reel has nothing left to mark.
    if (shown_ == 0) {
        const double time = position();
        for (size_t i = 0; i < marks_.size(); ++i) {
            const storylab::Mark& mark = marks_[i];
            const QRectF rect(area.x() + mark.x * area.width(), area.y() + mark.y * area.height(), mark.width * area.width(),
                              mark.height * area.height());
            box(rect, time >= mark.from && time <= mark.to);
            p.setPen(Qt::white);
            p.drawText(rect.adjusted(5, 2, 0, 0), Qt::AlignLeft | Qt::AlignTop, QString::number(i + 1));
        }
    }
    if (dragging_) box(QRectF(dragStart_, dragEnd_).normalized().intersected(area), true);
}

void Player::mousePressEvent(QMouseEvent* event) {
    if (!drawing_) {
        togglePlay();
    } else if (event->button() == Qt::LeftButton && !versions_[shown_].picture.isNull()) {
        pause();
        dragging_ = true;
        dragStart_ = dragEnd_ = event->position();
    }
}

void Player::mouseMoveEvent(QMouseEvent* event) {
    if (!dragging_) return;
    dragEnd_ = event->position();
    update();
}

void Player::mouseReleaseEvent(QMouseEvent* event) {
    if (!dragging_) return;
    dragEnd_ = event->position();
    dragging_ = false;
    update();
    const QRectF area = pictureArea(), box = QRectF(dragStart_, dragEnd_).normalized().intersected(area);
    // A click or a tiny slip is not a box.
    if (box.width() < 6 || box.height() < 6) return;
    storylab::Mark mark;
    mark.x = (box.x() - area.x()) / area.width();
    mark.y = (box.y() - area.y()) / area.height();
    mark.width = box.width() / area.width();
    mark.height = box.height() / area.height();
    emit drawn(mark);
}
