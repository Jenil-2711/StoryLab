#pragma once

#include <QHash>
#include <QImage>
#include <QTimer>
#include <QVector>
#include <QWidget>

#include "app/project.h"

class QPushButton;

// The clips of a project in a row. The white line in the middle stands still,
// and the clips move under it. Click a clip to choose it, drag its white ends to
// trim it, and drag the clip itself to move it.
class ClipTimeline : public QWidget {
    Q_OBJECT
public:
    static constexpr double kPicturesPerSecond = 2;
    static constexpr int kClipHeight = 60;
    static constexpr const char* kReelMime = "application/x-storylab-reel";

    explicit ClipTimeline(QWidget* parent = nullptr);

    void setClips(const QVector<ProjectClip>& clips);
    void setReel(const QString& reel, const QString& name, double length);
    void setPictures(const QString& reel, const QVector<QImage>& pictures);
    void setPosition(double seconds);
    void setZoom(double pixelsPerSecond);
    void choose(int index);
    int chosen() const { return chosen_; }

    QRectF clipArea(int index) const;  // where a clip is drawn

signals:
    void scrolled(double seconds);
    void chose(int index);
    void trimStarted(int index);
    void trimmed(int index, double start, double end);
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
    enum class Doing { Nothing, Scrolling, Pressing, Moving, TrimmingStart, TrimmingEnd };

    double left() const;  // where the video begins, in pixels
    double length() const;
    void scrollTo(double seconds);
    int clipAt(const QPointF& point) const;
    int placeFor(double x, int without) const;  // where a clip dropped here would go
    Doing handleAt(const QPointF& point) const;
    void paintClip(QPainter& p, const ProjectClip& clip, const QRectF& area) const;
    void dragTo(const QPointF& point);

    struct Source {
        QString name;
        double length = 0;
        QVector<QImage> pictures;
    };
    QHash<QString, Source> reels_;
    QVector<ProjectClip> clips_;
    double position_ = 0, zoom_ = 62;
    int chosen_ = -1;

    Doing doing_ = Doing::Nothing;
    QPointF pressed_, mouse_;
    double pressedPosition_ = 0;
    int held_ = -1, place_ = -1;
    ProjectClip heldClip_;
    double shift_ = 0;  // keeps the other end still while the start is trimmed
    QTimer edge_;       // scrolls on while something is held near the side
    QPushButton* cut_;
};
