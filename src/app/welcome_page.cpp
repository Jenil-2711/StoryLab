#include "app/welcome_page.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

#include "app/room.h"
#include "app/theme.h"

namespace {

constexpr int kColumn = 406;

QIcon google() {
    QPixmap pixmap(120, 120);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(4, 4);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(0, 0, 30, 30);
    // A ring in four colours, with the bar of the G.
    const QRectF ring(8, 8, 14, 14);
    const auto arc = [&](int from, int span, const QColor& colour) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(colour, 3.6, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(ring, from * 16, span * 16);
    };
    arc(38, 117, QColor(0xea, 0x43, 0x35));
    arc(150, 62, QColor(0xfb, 0xbc, 0x05));
    arc(208, 107, QColor(0x34, 0xa8, 0x53));
    arc(-48, 52, QColor(0x42, 0x85, 0xf4));
    p.fillRect(QRectF(15, 13.3, 8.6, 3.5), QColor(0x42, 0x85, 0xf4));
    return pixmap;
}

// A button with a light that follows the mouse.
class LitButton : public QPushButton {
public:
    LitButton(const QString& text, bool bright) : QPushButton(google(), "  " + text), bright_(bright) {
        setIconSize({30, 30});
        setFixedHeight(58);
        setCursor(Qt::PointingHandCursor);
        setMouseTracking(true);
        setFocusPolicy(Qt::TabFocus);
        setAccessibleName(text);
    }

protected:
    void mouseMoveEvent(QMouseEvent* event) override {
        mouse_ = event->position();
        update();
        QPushButton::mouseMoveEvent(event);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const QRectF area = QRectF(rect()).adjusted(1, 1, -1, -1);
        QPainterPath shape;
        shape.addRoundedRect(area, 14, 14);
        if (bright_) {
            QLinearGradient colours(0, 0, width(), height());
            colours.setColorAt(0, QColor(0x7b, 0x5c, 0xff));
            colours.setColorAt(1, QColor(0x2a, 0x9c, 0xf2));
            p.fillPath(shape, colours);
        } else {
            p.fillPath(shape, QColor(0x1c, 0x1b, 0x26));
        }
        if (underMouse()) {
            QRadialGradient light(mouse_, 110);
            light.setColorAt(0, QColor(255, 255, 255, isDown() ? 110 : 76));
            light.setColorAt(1, QColor(255, 255, 255, 0));
            p.fillPath(shape, light);
        }
        p.setPen(hasFocus() ? QPen(Qt::white, 2) : bright_ ? QPen(Qt::NoPen) : QPen(QColor(255, 255, 255, 52), 1));
        p.setBrush(Qt::NoBrush);
        p.drawPath(shape);
        QFont bold = font();
        bold.setPixelSize(16);
        bold.setWeight(QFont::DemiBold);
        p.setFont(bold);
        const int words = p.fontMetrics().horizontalAdvance(text()), left = (width() - words - 34) / 2;
        icon().paint(&p, QRect(left, (height() - 30) / 2, 30, 30));
        p.setPen(Qt::white);
        p.drawText(QRect(left + 34, 0, words + 4, height()), Qt::AlignVCenter, text());
    }

private:
    bool bright_;
    QPointF mouse_;
};

// The name of the app, white with the light of the room in it.
class Name : public QLabel {
public:
    explicit Name(Room* room) : QLabel("StoryLab"), room_(room) {
        setFixedHeight(104);
        setAccessibleName("StoryLab");
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QFont big = font();
        big.setPixelSize(82);
        big.setWeight(QFont::Bold);
        big.setLetterSpacing(QFont::AbsoluteSpacing, -4);
        QPainterPath words;
        words.addText(-4, 80, big, text());
        QLinearGradient colours(0, 0, words.boundingRect().right(), 60);
        colours.setColorAt(0.35, Qt::white);
        colours.setColorAt(1, room_->accent());
        p.fillPath(words, colours);
    }

private:
    Room* room_;
};

QLabel* words(const QString& text, int size, const QColor& colour) {
    auto* label = new QLabel(text);
    label->setStyleSheet(QString("font-size: %1px; color: %2; background: transparent;").arg(size).arg(colour.name()));
    return label;
}

const QColor kSoft(0xd8, 0xd3, 0xea);

}  // namespace

WelcomePage::WelcomePage(QWidget* parent) : QWidget(parent), room_(new Room(this)), column_(new QWidget(this)) {
    column_->setObjectName("scrolled");
    column_->setFixedWidth(kColumn);
    auto* column = new QVBoxLayout(column_);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addStretch(3);
    tag_ = new QLabel("✦  Your reels, your cut");
    column->addWidget(tag_);
    column->addSpacing(8);
    name_ = new Name(room_);
    column->addWidget(name_);
    column->addSpacing(8);
    auto* line = new QHBoxLayout;
    line->setSpacing(7);
    const char* const sayings[] = {"Clean it.", "Cut it.", "Make it yours."};
    for (int i = 0; i < 3; ++i) say_[i] = words(sayings[i], 21, kSoft);
    line->addWidget(say_[0]);
    line->addWidget(say_[1]);
    line->addStretch();
    column->addLayout(line);
    column->addSpacing(4);
    column->addWidget(say_[2]);
    column->addSpacing(34);
    signUp_ = new LitButton("Sign up with Google", true);
    logIn_ = new LitButton("Log in with Google", false);
    column->addWidget(signUp_);
    column->addSpacing(14);
    column->addWidget(logIn_);
    column->addSpacing(18);
    without_ = new QPushButton("Continue without an account  →");
    without_->setObjectName("without");
    without_->setCursor(Qt::PointingHandCursor);
    without_->setFocusPolicy(Qt::TabFocus);
    column->addWidget(without_, 0, Qt::AlignHCenter);
    column->addStretch(2);
    note_ = words("StoryLab works fully without an account.\nEverything stays on your computer.", 12, QColor(0x9a, 0x95, 0xb3));
    note_->setAlignment(Qt::AlignCenter);
    note_->setWordWrap(true);
    column->addWidget(note_);
    column->addSpacing(30);

    connect(room_, &Room::accentChanged, this, &WelcomePage::colourWords);
    connect(room_, &Room::cut, this, [this] { light(say_[1]); });
    connect(room_, &Room::added, this, [this] { light(say_[2]); });
    connect(without_, &QPushButton::clicked, this, &WelcomePage::finished);
    for (QPushButton* button : {signUp_, logIn_}) {
        connect(button, &QPushButton::clicked, this, [this] {
            note_->setText("Logging in with Google is not ready yet.\nFor now, please continue without an account.");
            note_->setStyleSheet("font-size: 13px; color: #ffffff; background: transparent;");
        });
    }
    colourWords();
}

void WelcomePage::colourWords() {
    tag_->setStyleSheet(QString("font-size: 15px; font-weight: 500; background: transparent; color: %1;").arg(room_->accent().name()));
    name_->update();
}

// Lights up some words for a moment.
void WelcomePage::light(QLabel* label) {
    const QString usual = QString("font-size: 21px; background: transparent; color: %1;").arg(kSoft.name());
    label->setStyleSheet("font-size: 21px; background: transparent; color: #ffffff;");
    QTimer::singleShot(900, label, [label, usual] { label->setStyleSheet(usual); });
}

void WelcomePage::resizeEvent(QResizeEvent*) {
    // As wide a margin as fits, so that small windows keep the whole monitor.
    const int margin = std::clamp(width() / 19, 24, 90), left = width() - kColumn - margin;
    room_->setGeometry(rect());
    room_->setWordsAt(left);
    column_->setGeometry(left, 0, kColumn, height());
}
