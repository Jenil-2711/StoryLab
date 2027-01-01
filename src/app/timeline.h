#pragma once

#include <QImage>
#include <QVector>
#include <QWidget>

// The reel as a strip of small pictures. The white line in the middle stands
// still and the strip moves under it. Drag the strip to move through the reel.
class Timeline : public QWidget {
    Q_OBJECT
public:
    static constexpr double kPicturesPerSecond = 2;
    static constexpr int kStripHeight = 56;

    explicit Timeline(QWidget* parent = nullptr);

    void setPictures(const QVector<QImage>& pictures);
    void setDuration(double seconds);
    void setPosition(double seconds);
    void setZoom(double pixelsPerSecond);

signals:
    void dragged(double seconds);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    void moveTo(double seconds);

    QVector<QImage> pictures_;
    double duration_ = 0, position_ = 0, zoom_ = 70;
    double grabbedAt_ = 0, grabbedPosition_ = 0;
    bool dragging_ = false;
};
