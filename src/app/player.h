#pragma once

#include <QAudioOutput>
#include <QImage>
#include <QMediaPlayer>
#include <QVideoSink>
#include <QWidget>
#include <vector>

#include "engine/marks.h"

// Shows a reel and plays it. It can hold the original and the clean version at
// once, and switch between them at the same moment.
class Player : public QWidget {
    Q_OBJECT
public:
    explicit Player(QWidget* parent = nullptr);

    void open(const QString& original, const QString& clean);
    void close();

    void showClean(bool clean);
    bool isShowingClean() const { return shown_ == 1; }

    bool isPlaying() const;
    void togglePlay();
    void pause();
    void step(int frames);

    double position() const;  // seconds
    double duration() const;
    void seek(double seconds);

    // Boxes drawn on top of the picture.
    void setMarks(const std::vector<storylab::Mark>& marks);
    void setDrawing(bool drawing);  // true: dragging the mouse draws a new box
    QRectF pictureArea() const;     // where the picture is inside this widget

    const QImage& picture() const { return versions_[shown_].picture; }  // the one on screen

signals:
    void positionChanged(double seconds);
    void durationChanged(double seconds);
    void playingChanged(bool playing);
    void drawn(const storylab::Mark& mark);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;

private:
    struct Version {
        QMediaPlayer* player = nullptr;
        QAudioOutput* sound = nullptr;
        QVideoSink* sink = nullptr;
        QImage picture;
        qint64 startAt = -1;  // where to go as soon as the video is ready
    };
    static void goTo(Version& version, qint64 ms);

    Version versions_[2];  // 0: original, 1: clean
    int shown_ = 0;
    std::vector<storylab::Mark> marks_;
    bool drawing_ = false;
    bool dragging_ = false;
    QPointF dragStart_, dragEnd_;
};
