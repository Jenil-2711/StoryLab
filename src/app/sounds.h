#pragma once

#include <QString>
#include <QVector>

// What is in a sound, for drawing it and for finding its beats.
struct Sound {
    static constexpr int kPerSecond = 50;
    QVector<float> loud;     // from 0 to 1, this many for every second
    QVector<double> beats;   // seconds
    double length = 0;
    bool isEmpty() const { return loud.isEmpty(); }
};

namespace sounds {

// Reads a video or a song. Empty if it has no sound.
Sound read(const QString& file);

// The moments where a sound suddenly gets louder, such as a drum.
QVector<double> findBeats(const QVector<float>& energy, double perSecond);

// The endings of files that can be added as music.
bool isSongName(const QString& file);

}  // namespace sounds
