#include "app/theme.h"

#include <QFile>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QTemporaryDir>
#include <cmath>

namespace theme {

namespace {

// Every icon is drawn on a square of 24 x 24.
void draw(QPainter& p, Icon which, const QColor& colour) {
    p.setPen(QPen(colour, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const auto solid = [&](const QPainterPath& path) {
        p.setPen(QPen(colour, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(colour);
        p.drawPath(path);
    };
    const auto triangle = [](double x1, double x2) {
        QPainterPath path(QPointF(x1, 5));
        path.lineTo(x2, 12);
        path.lineTo(x1, 19);
        path.closeSubpath();
        return path;
    };
    switch (which) {
        case Icon::Back:
            p.drawPolyline(QPolygonF({{14.5, 5.5}, {8, 12}, {14.5, 18.5}}));
            break;
        case Icon::Film:
            p.drawRoundedRect(QRectF(3, 5, 18, 14), 2.5, 2.5);
            p.drawLine(QPointF(7.5, 5), QPointF(7.5, 19));
            p.drawLine(QPointF(16.5, 5), QPointF(16.5, 19));
            for (const double y : {9.7, 14.3}) {
                p.drawLine(QPointF(3, y), QPointF(7.5, y));
                p.drawLine(QPointF(16.5, y), QPointF(21, y));
            }
            break;
        case Icon::Plus:
            p.drawLine(QPointF(12, 5), QPointF(12, 19));
            p.drawLine(QPointF(5, 12), QPointF(19, 12));
            break;
        case Icon::Play:
            solid(triangle(7.5, 18.5));
            break;
        case Icon::Pause: {
            QPainterPath path;
            path.addRoundedRect(QRectF(7, 5, 3.2, 14), 1, 1);
            path.addRoundedRect(QRectF(13.8, 5, 3.2, 14), 1, 1);
            solid(path);
            break;
        }
        case Icon::StepBack:
            solid(triangle(17, 8.5));
            p.drawLine(QPointF(6.5, 6), QPointF(6.5, 18));
            break;
        case Icon::StepForward:
            solid(triangle(7, 15.5));
            p.drawLine(QPointF(17.5, 6), QPointF(17.5, 18));
            break;
        case Icon::Download:
            p.drawLine(QPointF(12, 4), QPointF(12, 15));
            p.drawPolyline(QPolygonF({{7.5, 10.8}, {12, 15.3}, {16.5, 10.8}}));
            p.drawPolyline(QPolygonF({{4.5, 16}, {4.5, 20}, {19.5, 20}, {19.5, 16}}));
            break;
        case Icon::Sparkle: {
            const auto star = [](double x, double y, double r) {
                QPainterPath path(QPointF(x, y - r));
                path.quadTo(x, y, x + r, y);
                path.quadTo(x, y, x, y + r);
                path.quadTo(x, y, x - r, y);
                path.quadTo(x, y, x, y - r);
                return path;
            };
            solid(star(10, 13, 8));
            solid(star(18.5, 5.5, 3.5));
            break;
        }
        case Icon::More:
            p.setPen(Qt::NoPen);
            p.setBrush(colour);
            for (const double x : {5.5, 12.0, 18.5}) p.drawEllipse(QPointF(x, 12), 1.7, 1.7);
            break;
        case Icon::Check:
            p.drawPolyline(QPolygonF({{5, 12.5}, {10, 17.5}, {19, 7}}));
            break;
        case Icon::Down:
            p.drawPolyline(QPolygonF({{5, 8.5}, {12, 15.5}, {19, 8.5}}));
            break;
        case Icon::Undo:
        case Icon::Redo: {
            if (which == Icon::Redo) {
                p.translate(24, 0);
                p.scale(-1, 1);
            }
            p.drawPolyline(QPolygonF({{8, 5}, {4, 9}, {8, 13}}));
            QPainterPath path(QPointF(4, 9));
            path.lineTo(14, 9);
            path.cubicTo(20.5, 9, 20.5, 19, 14, 19);
            path.lineTo(10, 19);
            p.drawPath(path);
            break;
        }
        case Icon::Split:
            p.drawLine(QPointF(12, 3), QPointF(12, 21));
            p.drawPolyline(QPolygonF({{8, 7}, {4, 7}, {4, 17}, {8, 17}}));
            p.drawPolyline(QPolygonF({{16, 7}, {20, 7}, {20, 17}, {16, 17}}));
            break;
        case Icon::Trash:
            p.drawLine(QPointF(5, 7), QPointF(19, 7));
            p.drawPolyline(QPolygonF({{10, 7}, {10, 4.5}, {14, 4.5}, {14, 7}}));
            p.drawPolyline(QPolygonF({{7, 7}, {8, 20}, {16, 20}, {17, 7}}));
            break;
        case Icon::Pen:
            p.drawPolygon(QPolygonF({{5, 19}, {6, 15}, {16, 5}, {19, 8}, {9, 18}}));
            break;
        case Icon::Export:
            p.drawLine(QPointF(12, 15), QPointF(12, 4));
            p.drawPolyline(QPolygonF({{7.5, 8.5}, {12, 4}, {16.5, 8.5}}));
            p.drawPolyline(QPolygonF({{4.5, 15}, {4.5, 20}, {19.5, 20}, {19.5, 15}}));
            break;
        case Icon::Text:
            p.drawPolyline(QPolygonF({{5, 7.5}, {5, 5}, {19, 5}, {19, 7.5}}));
            p.drawLine(QPointF(12, 5), QPointF(12, 19));
            p.drawLine(QPointF(9, 19), QPointF(15, 19));
            break;
        case Icon::Music:
            p.drawPolyline(QPolygonF({{9, 18}, {9, 5.5}, {20, 3.5}, {20, 16}}));
            p.drawEllipse(QPointF(6.5, 18), 2.5, 2.5);
            p.drawEllipse(QPointF(17.5, 16), 2.5, 2.5);
            break;
        case Icon::Muted:
            p.drawPolygon(QPolygonF({{3.5, 9.5}, {3.5, 14.5}, {7, 14.5}, {11.5, 18.5}, {11.5, 5.5}, {7, 9.5}}));
            p.drawLine(QPointF(15.5, 9.5), QPointF(20.5, 14.5));
            p.drawLine(QPointF(20.5, 9.5), QPointF(15.5, 14.5));
            break;
        case Icon::Scissors:
            p.drawLine(QPointF(6.5, 4), QPointF(15.5, 16));
            p.drawLine(QPointF(17.5, 4), QPointF(8.5, 16));
            p.drawEllipse(QPointF(7, 18.3), 2.5, 2.5);
            p.drawEllipse(QPointF(17, 18.3), 2.5, 2.5);
            break;
        case Icon::Home:
            p.drawPolyline(QPolygonF({{4, 11.5}, {12, 4.5}, {20, 11.5}}));
            p.drawPolyline(QPolygonF({{6, 10.5}, {6, 19.5}, {18, 19.5}, {18, 10.5}}));
            break;
    }
}

}  // namespace

QIcon icon(Icon which, const QColor& colour) {
    QIcon result;
    const auto add = [&](const QColor& c, QIcon::Mode mode) {
        QPixmap pixmap(96, 96);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(4, 4);
        draw(p, which, c);
        p.end();
        result.addPixmap(pixmap, mode);
    };
    QColor faded = colour;
    faded.setAlphaF(0.3f);
    add(colour, QIcon::Normal);
    add(faded, QIcon::Disabled);
    return result;
}

QPixmap logo(int size) {
    const double ratio = qGuiApp ? qGuiApp->devicePixelRatio() : 1;
    QPixmap pixmap(int(size * ratio), int(size * ratio));
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(size / 24.0, size / 24.0);
    QLinearGradient gradient(0, 0, 24, 24);
    gradient.setColorAt(0, QColor(0x7b, 0x5c, 0xff));
    gradient.setColorAt(1, QColor(0x22, 0xb8, 0xf0));
    p.setPen(Qt::NoPen);
    p.setBrush(gradient);
    p.drawRoundedRect(QRectF(0, 0, 24, 24), 6, 6);
    p.translate(4.4, 3.6);
    p.scale(0.66, 0.66);
    draw(p, Icon::Sparkle, Qt::white);
    return pixmap;
}

QPixmap rounded(const QImage& picture, int size) {
    QPixmap pixmap(size * 2, size * 2);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath shape;
    shape.addRoundedRect(QRectF(0, 0, size, size), 6, 6);
    p.setClipPath(shape);
    p.fillRect(QRect(0, 0, size, size), Qt::black);
    if (!picture.isNull()) {
        const QSizeF s = QSizeF(picture.size()).scaled(size, size, Qt::KeepAspectRatioByExpanding);
        p.drawImage(QRectF(QPointF((size - s.width()) / 2, (size - s.height()) / 2), s), picture);
    }
    return pixmap;
}

QString timeText(double seconds) {
    const int tenths = int(std::floor(std::max(0.0, seconds) * 10 + 0.001));
    return QString("%1:%2.%3").arg(tenths / 600).arg(tenths / 10 % 60, 2, 10, QChar('0')).arg(tenths % 10);
}

// Style sheets can only show pictures from a file, so icons are drawn into one.
static QString iconFile(Icon which, const QString& name) {
    static QTemporaryDir folder;
    const QString file = folder.filePath(name);
    if (!QFile::exists(file)) icon(which, Qt::white).pixmap(96, 96).save(file);
    return file;
}

QString styleSheet() {
    return QString(R"(
        QWidget { color: %text; font-size: 13px; }
        QMainWindow, QStackedWidget, #page { background: %window; }
        QToolTip { background: %raised; color: %text; border: 1px solid %border; padding: 4px; }
        #panel, #videoArea { background: %panel; border: 1px solid %border; border-radius: 8px; }
        #sidebar { background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #1b1a26, stop:0.35 %window, stop:1 %window);
                   border-right: 1px solid %border; }
        #timeline { background: %window; border-top: 1px solid %border; }
        #title { font-size: 20px; font-weight: 600; }
        #appName { font-size: 18px; font-weight: 600; }
        #heading { font-size: 15px; font-weight: 600; }
        #quiet { color: %quiet; }
        #good { color: %good; }
        #problem { color: #ff8a80; }
        QPushButton { background: %raised; border: none; border-radius: 7px; padding: 8px 14px; }
        QPushButton:hover { background: #363941; }
        QPushButton:pressed { background: #23252a; }
        QPushButton:disabled { color: #5d606a; background: #222429; }
        QPushButton:focus { outline: none; border: 1px solid %accent; }
        #primary { background: %accent; font-weight: 600; }
        #primary:hover { background: #3d8cff; }
        #primary:pressed { background: #1a68da; }
        #primary:disabled { background: #22395c; color: #7f8ba0; }
        #tool { background: transparent; padding: 5px; }
        #tool:hover { background: %raised; }
        #nav { background: %raised; text-align: left; padding: 11px 14px; font-size: 14px; }
        #segment { background: transparent; color: %quiet; padding: 5px 14px; border-radius: 6px; }
        #segment:checked { background: #3a3d45; color: %text; }
        #segment:disabled { background: transparent; color: #50535c; }
        #sources { background: transparent; }
        #source { background: transparent; border: none; border-radius: 7px; color: %quiet; font-size: 11px; padding: 6px 0; }
        #source:hover { background: #24262b; }
        #source:checked { background: %raised; color: %text; }
        #source:focus { border: 1px solid %accent; }
        #words { background: #15161a; border: 1px solid #3a3d45; border-radius: 7px; padding: 4px 6px; font-size: 14px; }
        #words:focus { border-color: %accent; }
        #letter { padding: 0; font-weight: 700; }
        #letter:checked { background: %accent; }
        #tab { background: transparent; color: %quiet; font-size: 15px; font-weight: 600; padding: 6px 2px; border-radius: 0; border-bottom: 2px solid transparent; }
        #tab:hover { color: %text; }
        #tab:checked { color: %text; border-bottom: 2px solid %accent; }
        #action { background: transparent; padding: 6px 10px; }
        #action:hover { background: %raised; }
        #action:disabled { color: #50535c; }
        #without { background: transparent; color: #d8d3ea; font-size: 15px; padding: 8px 14px; }
        #without:hover { color: #ffffff; background: #ffffff14; }
        #round { background: %accent; border-radius: 12px; padding: 0; }
        #round:hover { background: #3d8cff; }
        #name { background: transparent; border: 1px solid transparent; border-radius: 6px; font-size: 15px; font-weight: 600; padding: 4px 8px; }
        #name:hover { border-color: %border; }
        #name:focus { background: #15161a; border-color: %accent; }
        #line { background: %border; max-height: 1px; min-height: 1px; }
        #segments { background: #15161a; border-radius: 8px; }
        QCheckBox { spacing: 10px; font-size: 14px; }
        QCheckBox::indicator { width: 18px; height: 18px; border-radius: 5px; border: 1px solid #4a4d57; background: #15161a; }
        QCheckBox::indicator:checked { background: %accent; border-color: %accent; image: url("%tick"); }
        QCheckBox:disabled { color: #5d606a; }
        #row { text-align: left; padding: 6px 10px; }
        #banner { background: %panel; border: 1px solid %border; border-radius: 8px; }
        QSlider::groove:horizontal:disabled, QSlider::handle:horizontal:disabled { background: #3a3d45; }
        QSlider::sub-page:horizontal { background: %accent; border-radius: 1px; }
        QSlider::sub-page:horizontal:disabled { background: #3a3d45; }
        QComboBox { background: %raised; border: none; border-radius: 7px; padding: 8px 12px; }
        QComboBox:disabled { color: #5d606a; background: #222429; }
        QComboBox:focus { border: 1px solid %accent; }
        QComboBox::drop-down { border: none; width: 24px; }
        QComboBox::down-arrow { image: url("%down"); width: 12px; height: 12px; }
        QComboBox QAbstractItemView { background: %raised; border: 1px solid #3a3d45; selection-background-color: %accent; outline: none; }
        QProgressBar { background: #15161a; border: none; border-radius: 4px; height: 8px; max-height: 8px; }
        QProgressBar::chunk { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #7b5cff, stop:1 #22b8f0); border-radius: 4px; }
        QSlider::groove:horizontal { height: 3px; background: #3a3d45; border-radius: 1px; }
        QSlider::handle:horizontal { width: 14px; height: 14px; margin: -6px 0; border-radius: 7px; background: %text; }
        QListWidget { background: transparent; border: none; outline: none; }
        QListWidget::item { border-radius: 8px; padding: 6px; color: %text; }
        QListWidget::item:selected { background: %raised; color: %text; }
        QListWidget::item:hover:!selected { background: #24262b; }
        QScrollArea { background: transparent; border: none; }
        #scrolled { background: transparent; }
        QScrollBar:vertical { background: transparent; width: 9px; }
        QScrollBar::handle:vertical { background: #3a3d45; border-radius: 4px; min-height: 30px; }
        QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; height: 0; }
        QMenuBar { background: %window; color: %text; }
        QMenuBar::item:selected { background: %raised; }
        QMenu { background: %raised; border: 1px solid #3a3d45; padding: 5px; }
        QMenu::item { padding: 6px 18px; border-radius: 5px; }
        QMenu::item:selected { background: %accent; }
        QMessageBox, QDialog { background: %panel; }
    )")
        .replace("%text", kText.name())
        .replace("%window", kWindow.name())
        .replace("%panel", kPanel.name())
        .replace("%raised", kRaised.name())
        .replace("%border", kBorder.name())
        .replace("%quiet", kQuiet.name())
        .replace("%accent", kAccent.name())
        .replace("%good", kGood.name())
        .replace("%tick", iconFile(Icon::Check, "tick.png"))
        .replace("%down", iconFile(Icon::Down, "down.png"));
}

}  // namespace theme
