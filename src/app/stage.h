#pragma once

#include <QAudioOutput>
#include <QElapsedTimer>
#include <QImage>
#include <QMediaPlayer>
#include <QTimer>
#include <QVector>
#include <QVideoSink>
#include <QWidget>

#include "app/text_art.h"
#include "engine/export.h"

// Shows a project as the finished video will look, and plays from one clip to
// the next. While one clip plays, a second player already gets the next one
// ready, so there is no wait in between.
class Stage : public QWidget {
    Q_OBJECT
public:
    explicit Stage(QWidget* parent = nullptr);

    // If only the sound or the shape of clips is different, it goes on playing.
    void setClips(const QVector<storylab::Clip>& clips);
    void setTexts(const QVector<TextItem>& texts);
    void setMusic(const QVector<storylab::Music>& music);
    void chooseText(int index);  // -1: none
    QRectF textArea(int index) const;  // where a text is, in this widget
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
    void textChosen(int index);
    void textEditWanted(int index);
    void textGrabbed();  // someone begins to move it or change its size
    void textMoved(int index, double x, double y);
    void textSized(int index, int size);
    void textReleased();

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;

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

    // A song, with a player of its own.
    struct Song {
        storylab::Music music;
        QMediaPlayer* player = nullptr;
        QAudioOutput* sound = nullptr;
        bool running = false;
        QElapsedTimer checked;
    };
    struct Art {
        TextItem text;
        QImage picture;
        QRectF area;  // in the finished video
    };
    enum class Doing { Nothing, Moving, Sizing };

    QRectF handles() const;  // the frame around the chosen text
    QRectF frame() const;  // where the finished video is in this widget
    int textAt(const QPointF& point) const;
    int cornerAt(const QPointF& point) const;
    void followSongs();
    void stopSongs();
    void setLoudness();
    void paintTexts(QPainter& p, const QRectF& frame);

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

    QVector<Art> texts_;
    QVector<Song> songs_;
    int chosen_ = -1;
    Doing doing_ = Doing::Nothing;
    bool grabbed_ = false, centredX_ = false, centredY_ = false;
    QPointF pressed_;
    TextItem held_;
};
