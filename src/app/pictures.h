#pragma once

#include <QImage>
#include <QString>
#include <QVector>

// Still pictures from a video, for thumbnails and for the timeline.
namespace pictures {

// One picture. Empty if it cannot be read.
QImage at(const QString& video, double second, int height);

// Pictures at even steps through the whole video.
QVector<QImage> strip(const QString& video, double perSecond, int height);

}  // namespace pictures
