#pragma once

#include <QColor>
#include <QImage>
#include <QRectF>
#include <QString>
#include <QVector>

// A text on the video. Places go from 0 to 1, where 0 is the left or top.
struct TextItem {
    QString words;
    double at = 0;      // when it appears, in seconds
    double length = 3;
    double x = 0.5, y = 0.5;  // its middle
    int size = 90;            // in pixels of the finished video
    QString font;             // empty: the one the system uses
    bool bold = true;
    bool italic = false;
    QColor colour = Qt::white;
    int outline = 0;  // how thick the black line around the letters is
    QColor back;      // a box behind the words; not valid: none
    double fadeIn = 0.3, fadeOut = 0.3;

    bool operator==(const TextItem& other) const;
};

struct TextStyle {
    QString name;
    TextItem text;
};

namespace text_art {

// The ready-made styles to begin with.
const QVector<TextStyle>& styles();

// Draws a text in the size of the finished video. The preview and the export both
// use this picture, so they always look the same. "area" receives where it goes.
QImage draw(const TextItem& text, QRectF* area);

}  // namespace text_art
