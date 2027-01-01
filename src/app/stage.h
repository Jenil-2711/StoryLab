#pragma once

#include <QAudioOutput>
#include <QElapsedTimer>
#include <QImage>
#include <QMediaPlayer>
#include <QTimer>
#include <QVector>
#include <QVideoSink>
#include <QWidget>

#include "engine/export.h"

// Shows a project as the finished video will look, and plays from one clip to
// the next. While one clip plays, a second player already gets the next one
// ready, so there is no wait in between.
class Stage : public QWidget {
    Q_OBJECT
public:
    explicit Stage(QWidget* parent = nullptr);

    void setClips(const QVector<storylab::Clip>& clips);
    void close() { setClips({}); }

    double position() const { return position_; }
    double length() const;
    void seek(double seconds);
    // Shows one moment of a file, for while someone trims a clip.
    void peek(const storylab::Clip& clip, double second);

    bool isPlaying() const { return playing_; }
    void togglePlay();
    void pause();

    bool hasPicture() const { return !shown_.isNull(); }
    const QImage& picture() const { return shown_; }

signals:
    void positionChanged(double seconds);
    void playingChanged(bool playing);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override { togglePlay(); }

private:
    struct Slot {
        QMediaPlayer* player = nullptr;
        QAudioOutput* sound = nullptr;
        QVideoSink* sink = nullptr;
        QImage picture;        // the latest one
        qint64 wanted = -1;    // where to go once the video is ready, in milliseconds
        int clip = -1;         // what it was prepared for
        double seen = -1;      // the time of the latest picture, in seconds; -1: not known
        QElapsedTimer since;   // since that picture arrived
    };

    static double clock(const Slot& slot);
    void load(Slot& slot, const storylab::Clip& clip, double second);
    void goTo(Slot& slot, qint64 ms);
    void show(int index, double inside);
    void prepareNext();
    void startNextEarly(double remaining);
    void follow();
    void stop();
    double startOf(int index) const;

    QVector<storylab::Clip> clips_;
    Slot slots_[2];
    int active_ = 0;
    int index_ = -1;  // the clip that is shown
    double position_ = 0;
    bool playing_ = false;
    bool early_ = false;        // the next clip already runs, silent and out of sight
    bool measuring_ = false;
    double latency_ = 0.05;     // how long a player takes to get going, in seconds
    QElapsedTimer sinceEarly_;
    QTimer timer_;
    QImage shown_;
    storylab::Fit fit_ = storylab::Fit::ShowAll;
};
