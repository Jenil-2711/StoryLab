#include "app/room.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>

#include "app/theme.h"
#include "engine/parallel.h"

static void loadPictures() { Q_INIT_RESOURCE(welcome); }

namespace {

// Everything is laid out for a window of this size, and then scaled.
constexpr double kWidth = 1280, kHeight = 800;
// The picture of the room sticks out a little on every side, so that it can
// move with the mouse.
const QRectF kRoomArea(-14, -14, 1308, 828);
// The corners of the monitor and the ring on the headphones, in that layout.
const QPointF kCorners[4] = {{67.8, 218.6}, {503.0, 216.6}, {505.1, 451.9}, {77.6, 472.1}};
const QPointF kRing(517, 320);

// The screen on the monitor has its own size.
constexpr int kScreenW = 1200, kScreenH = 675;
constexpr double kLine = 600, kZoom = 1.35, kGap = 6;
const QPointF kCut(600, 640);

struct Look {
    const char* file;
    int light[3];
};
const Look kLooks[] = {{"peak", {255, 138, 74}}, {"sea", {70, 170, 225}},  {"street", {255, 70, 190}},
                       {"dune", {255, 178, 96}}, {"wood", {92, 222, 178}}, {"camp", {120, 128, 255}}};
constexpr int kLookCount = 6;

const int kLampColours[][3] = {{255, 150, 70}, {255, 190, 110}, {255, 70, 140}, {190, 90, 255}, {70, 150, 255}, {60, 215, 255}, {255, 215, 160}};

QRectF smallPicture(int i) { return {18.0 + i % 2 * 112, 62.0 + i / 2 * 84, 102, 66}; }

// How loud the sound is at a place on the timeline.
double loudness(double x) { return (0.2 + 0.8 * std::abs(std::sin(x * 0.021) * std::sin(x * 0.0067 + 1))) * (0.55 + 0.45 * std::abs(std::sin(x * 1.7))); }

double chance() { return QRandomGenerator::global()->generateDouble(); }

// Fills a rectangle with the middle of a picture.
void cover(QPainter& p, const QImage& image, const QRectF& to, double zoom = 1, double across = 0) {
    const double scale = std::max(to.width() / image.width(), to.height() / image.height()) * zoom;
    const QSizeF size(to.width() / scale, to.height() / scale);
    p.drawImage(to, image, QRectF(QPointF((image.width() - size.width()) / 2 * (1 + across), (image.height() - size.height()) / 2), size));
}

void rounded(QPainter& p, const QRectF& area, double radius, const QBrush& brush) {
    p.setPen(Qt::NoPen);
    p.setBrush(brush);
    p.drawRoundedRect(area, radius, radius);
}

QFont sized(QFont font, int pixels, bool bold = false) {
    font.setPixelSize(pixels);
    font.setWeight(bold ? QFont::DemiBold : QFont::Normal);
    return font;
}

}  // namespace

Room::Room(QWidget* parent) : QWidget(parent) {
    loadPictures();
    setMouseTracking(true);
    setCursor(Qt::OpenHandCursor);
    setAttribute(Qt::WA_OpaquePaintEvent);
    roomFull_ = QImage(":/welcome/room.jpg").convertToFormat(QImage::Format_RGB888);
    lightFull_ = QImage(":/welcome/light.jpg").convertToFormat(QImage::Format_RGB888);
    coverFull_ = QImage(":/welcome/cover.jpg").convertToFormat(QImage::Format_Grayscale8);
    for (const Look& look : kLooks) films_ << QImage(QString(":/welcome/%1.jpg").arg(look.file)).convertToFormat(QImage::Format_RGB32);
    screen_ = QImage(kScreenW, kScreenH, QImage::Format_RGB32);
    clips_ = {{2, 210}, {0, 260}, {1, 230}, {5, 240}, {3, 200}, {4, 240}};
    std::copy_n(kLooks[2].light, 3, colour_);

    for (const auto& c : kLampColours) {
        QImage glow(96, 96, QImage::Format_ARGB32_Premultiplied);
        glow.fill(Qt::transparent);
        QPainter p(&glow);
        QRadialGradient light(48, 48, 46);
        for (const auto& [place, alpha] : {std::pair{0.0, 0.50}, {0.78, 0.58}, {0.92, 0.85}, {1.0, 0.0}}) light.setColorAt(place, QColor(c[0], c[1], c[2], int(alpha * 255)));
        p.fillRect(glow.rect(), light);
        p.end();
        glows_ << glow;
    }
    QRandomGenerator dice(11);  // the same city every time
    const auto roll = [&] { return dice.generateDouble(); };
    for (int i = 0; i < 150; ++i) {
        Lamp lamp;
        lamp.depth = roll();
        lamp.x = roll() * 1420 - 40;
        lamp.y = 440 - std::pow(roll(), 1.7) * 410;
        lamp.radius = (7 + roll() * 17) * (1.25 - lamp.depth * 0.55);
        lamp.strength = 0.16 + roll() * 0.62;
        lamp.phase = roll() * 7;
        lamp.colour = int(roll() * 7) % 7;
        lamp.blinks = roll() < 0.18;
        lamps_ << lamp;
    }
    timer_.setInterval(33);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, &Room::tick);
    clock_.start();
}

void Room::setWordsAt(int x) {
    wordsAt_ = x;
    update();
}

QColor Room::accent() const {
    const auto paler = [&](int i) { return int(colour_[i] + (255 - colour_[i]) * 0.35); };
    return {paler(0), paler(1), paler(2)};
}

double Room::length() const {
    double total = 0;
    for (const Piece& clip : clips_) total += clip.width * clip.grown + kGap;
    return total;
}

int Room::under(double* inside) const {
    double start = 0;
    for (int i = 0; i < clips_.size(); ++i) {
        const double size = clips_[i].width * clips_[i].grown + kGap;
        if (at_ < start + size || i + 1 == clips_.size()) {
            if (inside) *inside = std::clamp(at_ - start, 0.0, clips_[i].width);
            return i;
        }
        start += size;
    }
    return 0;
}

// ---------------------------------------------------------------- the room

QTransform Room::toWidget() const {
    const double scale = std::max(width() / kWidth, height() / kHeight);
    QPolygonF monitor;
    for (const QPointF& corner : kCorners) monitor << corner;
    QTransform onto;
    QTransform::quadToQuad(QPolygonF({{0, 0}, {kScreenW, 0}, {kScreenW, kScreenH}, {0, kScreenH}}), monitor, onto);
    const double shiftX = -lookNow_.x() * 14, shiftY = -lookNow_.y() * 9;
    return onto * QTransform::fromTranslate(shiftX, shiftY + (height() / scale - kHeight) / 2) * QTransform::fromScale(scale, scale);
}

QPointF Room::cutPoint() const { return toWidget().map(kCut); }
QPointF Room::picturePoint(int i) const { return toWidget().map(smallPicture(i).center()); }

void Room::prepare() {
    const double scale = std::max(width() / kWidth, height() / kHeight) * devicePixelRatioF();
    // Sharper than the picture itself is of no use.
    const double most = roomFull_.width() / kRoomArea.width() * 1.3;
    const QSize size = (kRoomArea.size() * std::min(scale, most)).toSize();
    if (size.isEmpty() || size == lit_.size()) return;
    const auto take = [&](const QImage& from, int channels) {
        const QImage scaled = from.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(from.format());
        QVector<uchar> values(size.width() * size.height() * channels);
        for (int y = 0; y < size.height(); ++y) std::copy_n(scaled.constScanLine(y), size.width() * channels, values.begin() + qsizetype(y) * size.width() * channels);
        return values;
    };
    room_ = take(roomFull_, 3);
    light_ = take(lightFull_, 3);
    cover_ = take(coverFull_, 1);
    lit_ = QImage(size, QImage::Format_ARGB32_Premultiplied);
    litFor_ = QColor();
}

// The light of the screen was painted as if it were white. So any colour can be
// put in afterwards, and the whole room follows.
void Room::lightUp() {
    const double flash = 1 + glitch_ * 0.5 * chance();
    const auto level = [&](int i) { return int(std::min(255.0, colour_[i] * flash)) & ~3; };
    const QColor now(level(0), level(1), level(2));
    if (now == litFor_ || lit_.isNull()) return;
    litFor_ = now;
    const int r = now.red(), g = now.green(), b = now.blue(), across = lit_.width();
    uchar* const bits = lit_.bits();
    const qsizetype line = lit_.bytesPerLine();
    const uchar *const room = room_.constData(), *const light = light_.constData(), *const cover = cover_.constData();
    const int bands = 16, high = lit_.height();
    storylab::inParallel(bands, [&](size_t band) {
        for (int y = high * int(band) / bands; y < high * int(band + 1) / bands; ++y) {
            QRgb* const to = reinterpret_cast<QRgb*>(bits + y * line);
            const uchar *const a = room + qsizetype(y) * across * 3, *const l = light + qsizetype(y) * across * 3, *const c = cover + qsizetype(y) * across;
            for (int x = 0; x < across; ++x) {
                const int red = std::min(255, a[x * 3] + l[x * 3] * r / 255), green = std::min(255, a[x * 3 + 1] + l[x * 3 + 1] * g / 255);
                const int blue = std::min(255, a[x * 3 + 2] + l[x * 3 + 2] * b / 255);
                // Light may shine where nothing covers what is behind it.
                to[x] = qRgba(red, green, blue, std::max({int(c[x]), red, green, blue}) > 250 ? 255 : std::max({int(c[x]), red, green, blue}));
            }
        }
    });
}

void Room::paintCity(QPainter& p, double scale) {
    QLinearGradient sky(0, 0, 0, 480);
    sky.setColorAt(0, QColor(0x0a, 0x08, 0x20));
    sky.setColorAt(0.6, QColor(0x1a, 0x10, 0x40));
    sky.setColorAt(1, QColor(0x3a, 0x16, 0x50));
    p.fillRect(QRectF(-20, -60, kWidth * 2, kHeight + 120), sky);
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    const double now = clock_.elapsed(), edge = wordsAt_ / scale + 120;
    for (const Lamp& lamp : lamps_) {
        const double near = 18 + lamp.depth * 34, x = lamp.x - lookNow_.x() * near, y = lamp.y - lookNow_.y() * near * 0.6;
        if (x - lamp.radius > edge) continue;
        p.setOpacity(lamp.strength * (lamp.blinks ? 0.55 + 0.45 * std::sin(now / 700 + lamp.phase * 3) : 0.92 + 0.08 * std::sin(now / 1600 + lamp.phase)));
        p.drawImage(QRectF(x - lamp.radius, y - lamp.radius, lamp.radius * 2, lamp.radius * 2), glows_[lamp.colour]);
    }
    p.setOpacity(1);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
}

// ---------------------------------------------------------------- the screen

void Room::paintScreen() {
    QPainter p(&screen_);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    double inside = 0;
    const int shown = under(&inside);
    const Piece& clip = clips_[shown];
    const int* const light = kLooks[clip.look].light;
    const QColor colour(light[0], light[1], light[2]), quiet = theme::kQuiet;
    const double now = clock_.elapsed();
    p.fillRect(screen_.rect(), QColor(0x10, 0x11, 0x16));
    for (const QRectF& panel : {QRectF(8, 44, 234, 300), QRectF(250, 44, 700, 300), QRectF(958, 44, 234, 300)}) rounded(p, panel, 8, QColor(0x17, 0x18, 0x1d));
    p.setPen(Qt::white);
    p.setFont(sized(font(), 17, true));
    p.drawText(QRectF(300, 8, 600, 30), Qt::AlignCenter, "Warrior edit");
    rounded(p, {1096, 9, 92, 27}, 7, theme::kAccent);
    p.setPen(Qt::white);
    p.setFont(sized(font(), 14, true));
    p.drawText(QRectF(1096, 9, 92, 27), Qt::AlignCenter, "Export");

    for (int i = 0; i < kLookCount; ++i) {
        const QRectF area = smallPicture(i);
        QPainterPath shape;
        shape.addRoundedRect(area, 7, 7);
        p.save();
        p.setClipPath(shape);
        cover(p, films_[i], area);
        p.restore();
        if (hover_ != i && clip.look != i) continue;
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(hover_ == i ? QColor(Qt::white) : colour, hover_ == i ? 4 : 2.5));
        p.drawPath(shape);
        if (hover_ != i) continue;
        const QPointF middle(area.right() - 16, area.top() + 16);
        rounded(p, {middle.x() - 12, middle.y() - 12, 24, 24}, 12, theme::kAccent);
        p.fillRect(QRectF(middle.x() - 6, middle.y() - 1.5, 12, 3), Qt::white);
        p.fillRect(QRectF(middle.x() - 1.5, middle.y() - 6, 3, 12), Qt::white);
    }

    // The film, slowly moving closer.
    const double far = (clip.from + inside) / 420;
    cover(p, films_[clip.look], {266, 56, 668, 276}, 1.06 + far * 0.16, std::sin(far * 2) * 0.5);

    // The colours in the picture, as real editors show them.
    const QRectF scope(974, 60, 202, 128);
    p.fillRect(scope, QColor(0x0b, 0x0c, 0x10));
    p.save();
    p.setClipRect(scope);
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    const QColor inks[3] = {QColor(255, 60, 70, 140), QColor(60, 255, 120, 128), QColor(70, 120, 255, 153)};
    for (int i = 0; i < 3; ++i) {
        QPainterPath hill(scope.bottomLeft());
        const double middle = light[i] / 255.0 * 202;
        for (int x = 0; x <= 204; x += 4) {
            const double high = std::exp(-std::pow(x - middle, 2) / 1500) * 88 + std::exp(-std::pow(x - middle * 0.45, 2) / 700) * 46 * (1 + 0.2 * std::sin(now / 300 + x));
            hill.lineTo(scope.left() + x, scope.bottom() - high * (0.85 + 0.15 * std::sin(now / 190 + x * 0.2 + i)));
        }
        hill.lineTo(scope.bottomRight());
        p.fillPath(hill, inks[i]);
    }
    p.restore();
    const char* const names[] = {"Light", "Colour", "Warmth"};
    for (int i = 0; i < 3; ++i) {
        const double y = 216 + i * 42, value = 0.3 + 0.5 * light[i * 2 % 3] / 255.0;
        p.setPen(quiet);
        p.setFont(sized(font(), 13));
        p.drawText(QPointF(976, y), names[i]);
        rounded(p, {976, y + 9, 198, 5}, 2.5, QColor(0x2f, 0x31, 0x38));
        rounded(p, {976, y + 9, 198 * value, 5}, 2.5, colour);
        rounded(p, {976 + 198 * value - 7, y + 4.5, 14, 14}, 7, Qt::white);
    }

    // The timeline.
    p.fillRect(QRectF(0, 352, kScreenW, 323), QColor(0x14, 0x15, 0x1a));
    const double start = kLine - at_ * kZoom;
    p.setFont(sized(font(), 12));
    for (int second = 0; second < 90; ++second) {
        const double x = start + second * 58;
        if (x < -40 || x > kScreenW + 40) continue;
        p.setPen(quiet);
        p.drawText(QPointF(x - 12, 378), QString("0:%1").arg(second, 2, 10, QChar('0')));
        p.fillRect(QRectF(x + 28, 370, 2, 7), QColor(0x3a, 0x3d, 0x45));
    }
    p.setFont(sized(font(), 14, true));
    for (const auto& [place, wide, words] : {std::tuple{70, 210, "T  Your title"}, {690, 230, "T  The end"}}) {
        const QRectF area(start + place * kZoom, 392, wide, 28);
        rounded(p, area, 6, QColor(0xd9, 0x54, 0x8c));
        p.setPen(Qt::white);
        p.drawText(area.adjusted(12, 0, 0, 0), Qt::AlignVCenter, words);
    }
    double x = start;
    QRectF chosen;
    for (int i = 0; i < clips_.size(); ++i) {
        const double wide = clips_[i].width * clips_[i].grown * kZoom;
        const QRectF area(x, 430, wide, 98);
        if (area.right() > 0 && area.left() < kScreenW && wide > 2) {
            QPainterPath shape;
            shape.addRoundedRect(area, 8, 8);
            p.save();
            p.setClipPath(shape);
            for (double tile = -std::fmod(clips_[i].from * kZoom, 174); tile < wide; tile += 174) cover(p, films_[clips_[i].look], {x + tile, 430, 175, 98});
            p.restore();
        }
        if (i == shown) chosen = area;
        x += wide + kGap * kZoom;
    }
    QPainterPath frame, hole;
    frame.addRoundedRect(chosen.adjusted(-13, -3, 13, 3), 9, 9);
    hole.addRoundedRect(chosen.adjusted(1, 2, -1, -2), 4, 4);
    p.fillPath(frame.subtracted(hole), Qt::white);

    // The sound, louder in the colour of the light near the line.
    rounded(p, {start, 542, x - start - 8, 54}, 8, QColor(0x15, 0x50, 0x6e));
    for (int i = std::max(0, int(-start / 7)); i * 7 + start < std::min<double>(kScreenW, x - 14); ++i) {
        const double place = start + 6 + i * 7, near = std::max(0.0, 1 - std::abs(place - kLine) / 150);
        const double high = std::min(48.0, loudness(i * 7) * 40 * (1 + near * 0.5 * (1 + std::sin(now / 60 + i))));
        QColor bar(0x7f, 0xd0, 0xee, 153);
        if (near > 0) bar = QColor(accent().red(), accent().green(), accent().blue(), int(255 * (0.6 + 0.4 * near)));
        p.fillRect(QRectF(place, 569 - high / 2, 4, high), bar);
    }

    for (int i = 5; i > 0; --i) p.fillRect(QRectF(kLine - 2 - i * 3, 366, 4 + i * 6, 250), QColor(colour.red(), colour.green(), colour.blue(), 22));
    p.fillRect(QRectF(kLine - 2, 360, 4, 258), Qt::white);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawPolygon(QPolygonF({{586, 358}, {614, 358}, {614, 368}, {600, 382}, {586, 368}}));

    p.save();
    p.translate(kCut);
    if (hover_ == Scissors) {
        p.scale(1.25, 1.25);
        rounded(p, {-23, -23, 46, 46}, 23, theme::kAccent);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::white, 3, Qt::SolidLine, Qt::RoundCap));
    for (const int side : {-1, 1}) {
        p.save();
        if (glitch_ > 0.5) p.rotate(side * -13);  // snip
        p.drawLine(QPointF(-9 * side, -16), QPointF(7 * side, 7));
        p.drawEllipse(QPointF(9 * side, 11), 5, 5);
        p.restore();
    }
    p.restore();

    QLinearGradient glare(0, 0, kScreenW * 0.5, kScreenH * 0.5);
    glare.setColorAt(0, QColor(255, 255, 255, 18));
    glare.setColorAt(0.7, QColor(255, 255, 255, 0));
    p.fillRect(screen_.rect(), glare);
    p.end();

    // Just after a cut, the picture breaks up for a moment.
    if (glitch_ <= 0) return;
    const QImage whole = screen_.copy();
    QPainter broken(&screen_);
    for (int i = 0; i < 14 * glitch_; ++i) {
        const QRectF part(0, chance() * kScreenH, kScreenW, 4 + chance() * 34);
        broken.drawImage(part.translated((chance() - 0.5) * 150 * glitch_, 0), whole, part);
    }
    broken.setCompositionMode(QPainter::CompositionMode_Plus);
    const QColor streaks[] = {QColor(255, 42, 109, 136), QColor(5, 217, 232, 136), QColor(255, 176, 0, 136)};
    for (int i = 0; i < 9; ++i) broken.fillRect(QRectF(chance() * kScreenW, chance() * kScreenH, 60 + chance() * 380, 2 + chance() * 8), streaks[i % 3]);
}

void Room::paintEvent(QPaintEvent*) {
    prepare();
    lightUp();
    paintScreen();
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const double scale = std::max(width() / kWidth, height() / kHeight), lower = (height() / scale - kHeight) / 2;
    const QTransform layout = QTransform::fromTranslate(0, lower) * QTransform::fromScale(scale, scale);
    p.setTransform(layout);
    paintCity(p, scale);
    // The screen lies behind the picture of the room, which has a hole for it.
    // That way the person sits in front of the monitor.
    p.setRenderHint(QPainter::Antialiasing);
    p.setTransform(toWidget());
    p.drawImage(0, 0, screen_);
    p.setTransform(layout);
    const QPointF shift(-lookNow_.x() * 14, -lookNow_.y() * 9);
    p.drawImage(kRoomArea.translated(shift), lit_);

    // The ring on the headphones beats with the sound.
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    const QPointF ring = kRing + shift;
    const double reach = 62 * (0.8 + 0.35 * beat_);
    QRadialGradient glow(ring, reach);
    const double strong = 0.25 + 0.75 * beat_;
    glow.setColorAt(0, QColor(255, 122, 42, int(150 * strong)));
    glow.setColorAt(0.35, QColor(255, 90, 26, int(50 * strong)));
    glow.setColorAt(1, QColor(255, 90, 26, 0));
    p.fillRect(QRectF(ring.x() - reach, ring.y() - reach, reach * 2, reach * 2), glow);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);

    // Dark towards the words, and at the bottom.
    p.resetTransform();
    const QColor dark(7, 7, 13), clear(7, 7, 13, 0);
    QLinearGradient across(wordsAt_ - 220, 0, wordsAt_ + 210, 0);
    across.setColorAt(0, clear);
    across.setColorAt(0.5, QColor(7, 7, 13, 214));
    across.setColorAt(1, dark);
    p.fillRect(rect(), across);
    QLinearGradient up(0, height(), 0, height() * 0.78);
    up.setColorAt(0, QColor(7, 7, 13, 200));
    up.setColorAt(1, clear);
    p.fillRect(rect(), up);
}

// ---------------------------------------------------------------- moving

void Room::tick() {
    const qint64 now = clock_.elapsed();
    const double passed = std::min<double>(60, now - before_);
    before_ = now;
    // Stand still while another app is in front, to save power.
    if (!window()->isActiveWindow() && !dragging_) return;
    for (Piece& clip : clips_) clip.grown = std::min(1.0, clip.grown + passed / 260);
    if (!dragging_) at_ += passed * 0.024;
    at_ += glide_;
    glide_ = std::abs(glide_) < 0.1 ? 0 : glide_ * 0.88;
    const double end = length() - kGap - 1;
    if (at_ > end) at_ = dragging_ ? end : 0;
    at_ = std::max(0.0, at_);
    glitch_ = std::max(0.0, glitch_ - passed / 260);
    beat_ += (loudness(at_ * kZoom) - beat_) * 0.4;
    lookNow_ += (look_ - lookNow_) * 0.11;

    const int* const wanted = kLooks[clips_[under(nullptr)].look].light;
    const QColor was = accent();
    for (int i = 0; i < 3; ++i) colour_[i] += (wanted[i] - colour_[i]) * std::min(1.0, passed / 170);
    if (accent() != was) emit accentChanged();
    update();
}

void Room::showEvent(QShowEvent*) {
    before_ = clock_.elapsed();
    timer_.start();
}

void Room::hideEvent(QHideEvent*) { timer_.stop(); }

void Room::resizeEvent(QResizeEvent*) { update(); }

int Room::hitAt(const QPointF& point) const {
    const QPointF on = toWidget().inverted().map(point);
    if (std::hypot(on.x() - kCut.x(), on.y() - kCut.y()) < 46) return Scissors;
    for (int i = 0; i < kLookCount; ++i) {
        if (smallPicture(i).contains(on)) return i;
    }
    return Nothing;
}

void Room::cutHere() {
    glitch_ = 1;
    double inside = 0;
    const int index = under(&inside);
    // Too close to an end, or already in very many pieces.
    if (inside < 14 || clips_[index].width - inside < 14 || clips_.size() > 18) return;
    Piece second = clips_[index];
    second.width -= inside;
    second.from += inside;
    clips_[index].width = inside;
    clips_.insert(index + 1, second);
    at_ += kGap + 1;
    emit cut();
}

void Room::add(int look) {
    if (clips_.size() > 18) return;
    const int place = under(nullptr) + 1;
    clips_.insert(place, {look, 190, 0, 0.02});
    at_ = 2;
    for (int i = 0; i < place; ++i) at_ += clips_[i].width * clips_[i].grown + kGap;
    glitch_ = 0.45;
    emit added();
}

void Room::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) return;
    dragging_ = true;
    moved_ = false;
    pressed_ = last_ = event->position();
    pressedAt_ = at_;
    pressedOn_ = hitAt(pressed_);
    glide_ = 0;
    setCursor(Qt::ClosedHandCursor);
}

void Room::mouseMoveEvent(QMouseEvent* event) {
    const QPointF point = event->position();
    look_ = {point.x() / width() - 0.5, point.y() / height() - 0.5};
    if (!dragging_) {
        hover_ = hitAt(point);
        setCursor(hover_ == Nothing ? Qt::OpenHandCursor : Qt::PointingHandCursor);
        return;
    }
    if (std::abs(point.x() - pressed_.x()) > 4) moved_ = true;
    const double scale = std::max(width() / kWidth, height() / kHeight);
    at_ = std::clamp(pressedAt_ - (point.x() - pressed_.x()) / scale * 1.6, 0.0, length() - kGap - 1);
    glide_ = std::clamp((last_.x() - point.x()) / scale, -12.0, 12.0);
    last_ = point;
    update();
}

void Room::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || !dragging_) return;
    dragging_ = false;
    setCursor(Qt::OpenHandCursor);
    if (moved_) return;
    glide_ = 0;
    if (pressedOn_ == Scissors) cutHere();
    else if (pressedOn_ != Nothing) add(pressedOn_);
}

void Room::leaveEvent(QEvent*) {
    hover_ = Nothing;
    look_ = {};
}

void Room::wheelEvent(QWheelEvent* event) {
    const QPoint by = event->pixelDelta().isNull() ? event->angleDelta() / 4 : event->pixelDelta();
    at_ = std::clamp(at_ - (std::abs(by.x()) > std::abs(by.y()) ? by.x() : by.y()) * 0.5, 0.0, length() - kGap - 1);
}
