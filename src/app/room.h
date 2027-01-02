#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QTimer>
#include <QTransform>
#include <QVector>
#include <QWidget>

// An editor's room at night, for the welcome page. The editing screen on the
// monitor is alive: drag to move through it, press its scissors to cut, and
// click a small picture to add that clip. The clip that is shown lights the room.
//
// The room itself is a picture, made with scripts/welcome. Only its light, the
// screen and the city outside are drawn while the page is open.
class Room : public QWidget {
    Q_OBJECT
public:
    explicit Room(QWidget* parent = nullptr);

    // Where the words begin. The room fades out towards them.
    void setWordsAt(int x);
    // The colour of the light right now, a little paler, to go with the words.
    QColor accent() const;

    int clipCount() const { return int(clips_.size()); }
    double position() const { return at_; }
    QPointF cutPoint() const;            // where the scissors are, in this widget
    QPointF picturePoint(int i) const;   // where a small picture is

signals:
    void accentChanged();
    void cut();
    void added();

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    struct Piece {
        int look;          // which of the small films it is from
        double width;      // its length, in units of the screen
        double from = 0;   // where it begins in the film
        double grown = 1;  // a new one grows to its full length
    };
    struct Lamp {
        double x, y, radius, strength, depth, phase;
        int colour;
        bool blinks;
    };
    enum Hit { Nothing = -1, Scissors = 100 };  // 0 to 5: a small picture

    void tick();
    void prepare();   // scales the room to the size of the window
    void lightUp();   // works out the room for the colour of the light
    void paintCity(QPainter& p, double scale);
    void paintScreen();
    void cutHere();
    void add(int look);
    double length() const;
    int under(double* inside) const;
    QTransform toWidget() const;  // from the screen to this widget
    int hitAt(const QPointF& point) const;

    QVector<QImage> films_;
    QVector<QImage> glows_;
    QImage roomFull_, lightFull_, coverFull_;
    QVector<uchar> room_, light_, cover_;  // scaled, three, three and one value per pixel
    QImage lit_;                            // the room as it looks now
    QColor litFor_;
    QImage screen_;
    QVector<Lamp> lamps_;

    QVector<Piece> clips_;
    double at_ = 150;
    double glide_ = 0, glitch_ = 0, beat_ = 0;
    double colour_[3];
    int hover_ = Nothing;
    bool dragging_ = false, moved_ = false;
    QPointF pressed_, last_;
    double pressedAt_ = 0;
    int pressedOn_ = Nothing;
    QPointF look_, lookNow_;  // where the mouse is, from -0.5 to 0.5
    int wordsAt_ = 800;
    QTimer timer_;
    QElapsedTimer clock_;
    qint64 before_ = 0;
};
