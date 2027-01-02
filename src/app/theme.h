#pragma once

#include <QColor>
#include <QIcon>
#include <QImage>
#include <QString>

// Colours, icons and the style of every control, in one place.
namespace theme {

inline const QColor kWindow(0x15, 0x16, 0x19);
inline const QColor kPanel(0x1d, 0x1e, 0x22);
inline const QColor kRaised(0x2a, 0x2c, 0x32);
inline const QColor kBorder(0x2b, 0x2d, 0x33);
inline const QColor kText(0xf2, 0xf3, 0xf5);
inline const QColor kQuiet(0x8b, 0x8e, 0x98);
inline const QColor kAccent(0x1f, 0x7a, 0xff);
inline const QColor kGood(0x3d, 0xd6, 0x8c);

enum class Icon { Back, Film, Plus, Play, Pause, StepBack, StepForward, Download, Sparkle, More, Check, Down, Home, Undo, Redo, Split, Trash, Pen, Export, Scissors, Text, Music, Muted };

// Icons are drawn by the app itself, so they stay sharp at any size.
QIcon icon(Icon which, const QColor& colour = kText);
QPixmap logo(int size);
// A square piece of a picture with round corners.
QPixmap rounded(const QImage& picture, int size);

QString styleSheet();
QString timeText(double seconds);

}  // namespace theme
