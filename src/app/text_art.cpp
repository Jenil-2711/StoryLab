#include "app/text_art.h"

#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <tuple>

#include "engine/export.h"

bool TextItem::operator==(const TextItem& other) const {
    const auto all = [](const TextItem& t) {
        return std::tie(t.words, t.at, t.length, t.x, t.y, t.size, t.font, t.bold, t.italic, t.outline, t.fadeIn, t.fadeOut);
    };
    return all(*this) == all(other) && colour == other.colour && back == other.back;
}

namespace text_art {

const QVector<TextStyle>& styles() {
    static const QVector<TextStyle> all = [] {
        TextItem title, quote, highlight, serif, credit;
        title.words = "BIG TITLE";
        title.size = 130;
        title.outline = 10;
        quote.words = "Write your\nquote here";
        quote.bold = false;
        quote.size = 76;
        highlight.words = "Highlight";
        highlight.size = 84;
        highlight.colour = QColor(0x14, 0x14, 0x14);
        highlight.back = QColor(0xff, 0xe1, 0x4d);
        serif.words = "Once upon a time";
        serif.font = "Georgia";
        serif.bold = false;
        serif.italic = true;
        serif.size = 88;
        credit.words = "Video by @creator";
        credit.bold = false;
        credit.size = 40;
        credit.y = 0.94;
        credit.length = 4;
        return QVector<TextStyle>{{"Title", title}, {"Quote", quote}, {"Highlight", highlight}, {"Serif", serif}, {"Credit", credit}};
    }();
    return all;
}

QImage draw(const TextItem& text, QRectF* area) {
    QFont font = text.font.isEmpty() ? QGuiApplication::font() : QFont(text.font);
    font.setPixelSize(std::clamp(text.size, 10, 600));
    font.setWeight(text.bold ? QFont::Bold : QFont::Medium);
    font.setItalic(text.italic);
    font.setHintingPreference(QFont::PreferNoHinting);
    const QFontMetricsF metrics(font);

    // Each line in the middle. Shapes instead of letters, so that the outline is even.
    QPainterPath letters;
    const QStringList lines = text.words.split('\n');
    double widest = 1;
    for (const QString& line : lines) widest = std::max(widest, metrics.horizontalAdvance(line));
    double y = metrics.ascent();
    for (const QString& line : lines) {
        letters.addText((widest - metrics.horizontalAdvance(line)) / 2, y, font, line);
        y += metrics.lineSpacing();
    }
    const double high = metrics.height() + metrics.lineSpacing() * double(lines.size() - 1);
    const double room = text.back.isValid() ? text.size * 0.28 : text.outline + 4.0;
    const double roomAbove = text.back.isValid() ? text.size * 0.10 : text.outline + 4.0;
    const QSize size(int(std::ceil(widest + 2 * room)), int(std::ceil(high + 2 * roomAbove)));

    // Whole pixels, so that it is equally sharp everywhere.
    const QPointF corner(std::round(text.x * storylab::kExportWidth - size.width() / 2.0), std::round(text.y * storylab::kExportHeight - size.height() / 2.0));
    if (area) *area = QRectF(corner, size);

    QImage image(size, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    if (text.back.isValid()) {
        p.setPen(Qt::NoPen);
        p.setBrush(text.back);
        p.drawRoundedRect(QRectF(image.rect()), text.size * 0.14, text.size * 0.14);
    }
    p.translate(room, roomAbove);
    if (text.outline > 0) p.strokePath(letters, QPen(text.colour.lightness() > 90 ? QColor(Qt::black) : QColor(Qt::white), text.outline * 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.fillPath(letters, text.colour);
    return image;
}

}  // namespace text_art
