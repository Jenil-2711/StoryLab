#pragma once

#include <QHash>
#include <QImage>
#include <QTimer>
#include <QVector>
#include <QWidget>

#include "app/project.h"
#include "app/sounds.h"

class QPushButton;

// A project in rows: texts above, the clips in the middle and music below. The white line in the middle stands still,
// and the clips move under it. Click a clip to choose it, drag its white ends to
// trim it, and drag the clip itself to move it.
class ClipTimeline : public QWidget {
    Q_OBJECT
public:
    static constexpr double kPicturesPerSecond = 2;
    static constexpr int kClipHeight = 60;
    static constexpr const char* kReelMime = "application/x-storylab-reel";

    explicit ClipTimeline(QWidget* parent = nullptr);

    void setContent(const Content& content);
    void setReel(const QString& reel, const QString& name, double length);
    void setPictures(const QString& reel, const QVector<QImage>& pictures);
    void setSound(const QString& reel, const Sound& sound);
    void setSong(const QString& file, const QString& name, const Sound& sound);
    void setSnapping(bool on) { snapping_ = on; }  // ends of clips jump to beats
    void setPosition(double seconds);
    void setZoom(double pixelsPerSecond);

    // What is chosen: a clip, a text, a piece of music, or nothing (-1).
    void choose(int clip);
    void chooseText(int text);
    void chooseMusic(int music);
    int chosen() const { return chosen_.kind == Kind::Clip ? chosen_.index : -1; }
    int chosenText() const { return chosen_.kind == Kind::Text ? chosen_.index : -1; }
    int chosenMusic() const { return chosen_.kind == Kind::Music ? chosen_.index : -1; }

    // Where things are drawn.
    QRectF clipArea(int index) const;
    QRectF textArea(int index) const;
    QRectF musicArea(int index) const;

signals:
    void scrolled(double seconds);
    void chose();
    void trimStarted(int index);
    void trimmed(int index, double start, double end);
    // A text or music, in seconds of the video. "fromStart": its start was moved.
    void textPlaced(int index, double at, double length);
    void musicPlaced(int index, double at, double length, bool fromStart);
    void trimEnded();
    void moved(int from, int to);
    void reelDropped(const QString& reel, int index);
    void cutPressed();

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dragMoveEvent(QDragMoveEvent*) override;
    void dragLeaveEvent(QDragLeaveEvent*) override;
    void dropEvent(QDropEvent*) override;

private:
    enum class Doing { Nothing, Scrolling, Pressing, Moving, Sliding, TrimmingStart, TrimmingEnd };
    enum class Kind { None, Clip, Text, Music };
    struct Pick {
        Kind kind = Kind::None;
        int index = -1;
    };

    double left() const;  // where the video begins, in pixels
    double length() const;
    void scrollTo(double seconds);
    Pick at(const QPointF& point) const;
    QRectF areaOf(const Pick& pick) const;
    int clipsTop() const;
    void pick(const Pick& pick);
    double snapped(double seconds, bool toBeats) const;
    void paintWave(QPainter& p, const QRectF& area, const Sound& sound, double from, const QColor& colour, const std::function<double(double)>& volume) const;
    int placeFor(double x, int without) const;  // where a clip dropped here would go
    Doing handleAt(const QPointF& point) const;
    void paintClip(QPainter& p, const ProjectClip& clip, const QRectF& area) const;
    void paintFrame(QPainter& p, const QRectF& area) const;
    void dragTo(const QPointF& point);

    struct Source {
        QString name;
        double length = 0;
        QVector<QImage> pictures;
        Sound sound;
    };
    QHash<QString, Source> reels_;
    QHash<QString, Source> songs_;
    Content content_;
    QVector<ProjectClip> clips_;
    QVector<int> lanes_;      // in which row each text is
    int laneCount_ = 0;
    QVector<double> beats_;   // in seconds of the video
    bool snapping_ = true;
    double position_ = 0, zoom_ = 62;
    Pick chosen_;

    Doing doing_ = Doing::Nothing;
    QPointF pressed_, mouse_;
    double pressedPosition_ = 0;
    int held_ = -1, place_ = -1;
    Kind heldKind_ = Kind::None;
    ProjectClip heldClip_;
    double heldAt_ = 0, heldLength_ = 0;
    double shift_ = 0;  // keeps the other end still while the start is trimmed
    QTimer edge_;       // scrolls on while something is held near the side
    QPushButton* cut_;
};
