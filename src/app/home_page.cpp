#include "app/home_page.h"

#include <QCoreApplication>
#include <QGridLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <functional>

#include "app/library.h"
#include "app/theme.h"

namespace {

constexpr int kCardWidth = 220;

// The big coloured card. It is a button, so the keyboard works too.
class StartCard : public QPushButton {
public:
    explicit StartCard(QWidget* parent) : QPushButton(parent) {
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(190);
        setMaximumWidth(720);
        setAccessibleName("Add reels");
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient gradient(0, 0, width(), height());
        gradient.setColorAt(0, underMouse() ? QColor(0x8c, 0x70, 0xff) : QColor(0x7b, 0x5c, 0xff));
        gradient.setColorAt(1, underMouse() ? QColor(0x3a, 0xc6, 0xfa) : QColor(0x22, 0xa8, 0xf0));
        p.setPen(hasFocus() ? QPen(Qt::white, 2) : QPen(Qt::NoPen));
        p.setBrush(gradient);
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 12, 12);
        theme::icon(theme::Icon::Sparkle, Qt::white).paint(&p, QRect(width() / 2 - 20, 42, 40, 40));
        p.setPen(Qt::white);
        QFont big = font();
        big.setPixelSize(17);
        big.setWeight(QFont::DemiBold);
        p.setFont(big);
        p.drawText(QRect(0, 92, width(), 26), Qt::AlignCenter, "Clean a reel");
        QFont small = font();
        small.setPixelSize(13);
        p.setFont(small);
        p.setPen(QColor(255, 255, 255, 210));
        p.drawText(QRect(0, 120, width(), 22), Qt::AlignCenter, "Drop your reels here, or click to choose them");
    }
};

// One reel: its picture, name and what was done.
class ReelCard : public QWidget {
public:
    ReelCard(const Reel& reel, const QImage& picture, QWidget* parent) : QWidget(parent), reel_(reel), picture_(picture) {
        setFixedSize(kCardWidth, 200);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setAccessibleName(reel.name());
        setToolTip(reel.name());
        more_ = new QPushButton(this);
        more_->setObjectName("tool");
        more_->setIcon(theme::icon(theme::Icon::More, theme::kQuiet));
        more_->setAccessibleName("More for " + reel.name());
        more_->setGeometry(kCardWidth - 38, 152, 30, 30);
    }
    QPushButton* moreButton() const { return more_; }
    std::function<void()> opened;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        QPainterPath shape;
        shape.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
        p.save();
        p.setClipPath(shape);
        p.fillRect(rect(), underMouse() ? theme::kRaised : theme::kPanel);
        const QRect top(0, 0, width(), 136);
        p.fillRect(top, Qt::black);
        if (!picture_.isNull()) {
            // Fill the card, cutting off what does not fit.
            const QSizeF size = QSizeF(picture_.size()).scaled(top.size(), Qt::KeepAspectRatioByExpanding);
            p.setClipRect(top, Qt::IntersectClip);
            p.drawImage(QRectF(QPointF((width() - size.width()) / 2, (136 - size.height()) / 2), size), picture_);
        }
        p.restore();
        p.setPen(QPen(hasFocus() ? theme::kAccent : theme::kBorder, 1));
        p.setBrush(Qt::NoBrush);
        p.drawPath(shape);

        const QString time = theme::timeText(reel_.isClean() ? reel_.cleanDuration : reel_.duration).section('.', 0, 0);
        QFont small = font();
        small.setPixelSize(12);
        p.setFont(small);
        const QRectF badge(10, 106, p.fontMetrics().horizontalAdvance(time) + 16, 21);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 170));
        p.drawRoundedRect(badge, 10, 10);
        p.setPen(Qt::white);
        p.drawText(badge, Qt::AlignCenter, time);

        QFont bold = font();
        bold.setPixelSize(13);
        bold.setWeight(QFont::DemiBold);
        p.setFont(bold);
        p.setPen(theme::kText);
        p.drawText(QRect(12, 145, width() - 56, 20), Qt::AlignVCenter,
                   p.fontMetrics().elidedText(reel_.name(), Qt::ElideRight, width() - 56));
        p.setFont(small);
        p.setPen(reel_.isClean() ? theme::kGood : theme::kQuiet);
        p.drawText(QRect(12, 167, width() - 56, 18), Qt::AlignVCenter, reel_.isClean() ? "Clean" : "Not cleaned yet");
    }
    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }
    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && rect().contains(event->pos()) && opened) opened();
    }
    void keyPressEvent(QKeyEvent* event) override {
        if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Space) && opened) {
            opened();
        } else {
            QWidget::keyPressEvent(event);
        }
    }

private:
    Reel reel_;
    QImage picture_;
    QPushButton* more_;
};

}  // namespace

HomePage::HomePage(Library* library, QWidget* parent) : QWidget(parent), library_(library) {
    setObjectName("page");
    setAttribute(Qt::WA_StyledBackground);
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);

    auto* sidebar = new QWidget;
    sidebar->setObjectName("sidebar");
    sidebar->setAttribute(Qt::WA_StyledBackground);
    sidebar->setFixedWidth(210);
    auto* side = new QVBoxLayout(sidebar);
    side->setContentsMargins(16, 34, 16, 18);
    auto* logo = new QLabel;
    logo->setPixmap(theme::logo(64));
    logo->setAlignment(Qt::AlignCenter);
    auto* name = new QLabel("StoryLab");
    name->setObjectName("appName");
    name->setAlignment(Qt::AlignCenter);
    auto* reels = new QPushButton(theme::icon(theme::Icon::Home), "  Reels");
    reels->setObjectName("nav");
    reels->setIconSize({20, 20});
    reels->setFocusPolicy(Qt::NoFocus);
    auto* version = new QLabel("Version " + QCoreApplication::applicationVersion());
    version->setObjectName("quiet");
    version->setAlignment(Qt::AlignCenter);
    side->addWidget(logo);
    side->addSpacing(8);
    side->addWidget(name);
    side->addSpacing(26);
    side->addWidget(reels);
    side->addStretch();
    side->addWidget(version);
    row->addWidget(sidebar);

    auto* main = new QVBoxLayout;
    main->setContentsMargins(28, 34, 28, 0);
    main->setSpacing(16);
    auto* title = new QLabel("Start creating");
    title->setObjectName("title");
    auto* start = new StartCard(this);
    connect(start, &QPushButton::clicked, this, &HomePage::chooseReels);
    count_ = new QLabel;
    count_->setObjectName("heading");
    empty_ = new QLabel("The reels you add will appear here.");
    empty_->setObjectName("quiet");
    grid_ = new QWidget;
    grid_->setObjectName("scrolled");
    layout_ = new QGridLayout(grid_);
    layout_->setContentsMargins(0, 0, 0, 24);
    layout_->setSpacing(16);
    layout_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    auto* scroll = new QScrollArea;
    scroll->setWidget(grid_);
    scroll->setWidgetResizable(true);
    scroll->viewport()->setAutoFillBackground(false);
    scroll->setFocusPolicy(Qt::NoFocus);
    main->addWidget(title);
    main->addWidget(start);
    main->addSpacing(12);
    main->addWidget(count_);
    main->addWidget(empty_);
    main->addWidget(scroll, 1);
    row->addLayout(main, 1);

    connect(library_, &Library::changed, this, &HomePage::refresh);
    refresh();
}

void HomePage::refresh() {
    qDeleteAll(cards_);
    cards_.clear();
    for (const Reel& reel : library_->reels()) {
        auto* card = new ReelCard(reel, library_->thumbnail(reel.id), grid_);
        const QString id = reel.id, name = reel.name();
        // Let the click finish first, because opening a reel changes the page.
        card->opened = [this, id] { QMetaObject::invokeMethod(this, [this, id] { emit openReel(id); }, Qt::QueuedConnection); };
        connect(card->moreButton(), &QPushButton::clicked, this, [this, id, name, button = card->moreButton()] {
            QMenu menu(this);
            const QAction* open = menu.addAction("Open");
            const QAction* remove = menu.addAction("Remove from StoryLab");
            const QAction* chosen = menu.exec(button->mapToGlobal(QPoint(0, button->height())));
            if (chosen == open) {
                emit openReel(id);
            } else if (chosen == remove) {
                const auto answer = QMessageBox::question(
                    this, "Remove reel",
                    "Remove \"" + name + "\" from StoryLab?\n\nIts clean copy inside StoryLab is deleted. Your original "
                    "and anything you downloaded stay where they are.",
                    QMessageBox::Cancel | QMessageBox::Yes, QMessageBox::Cancel);
                if (answer == QMessageBox::Yes) {
                    QMetaObject::invokeMethod(this, [this, id] { library_->remove(id); }, Qt::QueuedConnection);
                }
            }
        });
        cards_.append(card);
    }
    count_->setText(cards_.isEmpty() ? "Your reels" : QString("Your reels  %1").arg(cards_.size()));
    empty_->setVisible(cards_.isEmpty());
    arrange();
}

void HomePage::arrange() {
    const int available = std::max(kCardWidth, width() - 210 - 56 - 12);
    const int columns = std::max(1, (available + 16) / (kCardWidth + 16));
    for (int i = 0; i < cards_.size(); ++i) {
        layout_->addWidget(cards_[i], i / columns, i % columns);
        cards_[i]->show();
    }
}

void HomePage::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    arrange();
}
