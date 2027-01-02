#include "app/home_page.h"

#include <QButtonGroup>
#include <QCoreApplication>
#include <QDate>
#include <QGridLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <functional>

#include "app/library.h"
#include "app/project.h"
#include "app/queue.h"
#include "app/theme.h"

namespace {

constexpr int kCardWidth = 220;

// A big card that starts something. It is a button, so the keyboard works too.
class StartCard : public QPushButton {
public:
    StartCard(theme::Icon icon, const QString& title, const QString& about, bool bright)
        : icon_(icon), title_(title), about_(about), bright_(bright) {
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(190);
        setAccessibleName(title);
        setFocusPolicy(Qt::TabFocus);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool over = underMouse();
        QLinearGradient gradient(0, 0, width(), height());
        gradient.setColorAt(0, over ? QColor(0x8c, 0x70, 0xff) : QColor(0x7b, 0x5c, 0xff));
        gradient.setColorAt(1, over ? QColor(0x3a, 0xc6, 0xfa) : QColor(0x22, 0xa8, 0xf0));
        p.setPen(hasFocus() ? QPen(Qt::white, 2) : bright_ ? QPen(Qt::NoPen) : QPen(theme::kBorder, 1));
        p.setBrush(bright_ ? QBrush(gradient) : QBrush(over ? theme::kRaised : theme::kPanel));
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 12, 12);
        theme::icon(icon_, bright_ ? QColor(Qt::white) : QColor(0x8c, 0x7a, 0xff)).paint(&p, QRect(width() / 2 - 20, height() / 2 - 53, 40, 40));
        p.setPen(Qt::white);
        QFont big = font();
        big.setPixelSize(17);
        big.setWeight(QFont::DemiBold);
        p.setFont(big);
        p.drawText(QRect(0, height() / 2 - 3, width(), 26), Qt::AlignCenter, title_);
        QFont small = font();
        small.setPixelSize(13);
        p.setFont(small);
        p.setPen(QColor(255, 255, 255, 210));
        p.drawText(QRect(0, height() / 2 + 25, width(), 22), Qt::AlignCenter, about_);
    }

private:
    theme::Icon icon_;
    QString title_, about_;
    bool bright_;
};

}  // namespace

// One reel or project: its picture, length, name and a line about it.
class Card : public QWidget {
public:
    Card(const QString& id, const QString& name, double length, const QImage& picture, QWidget* parent)
        : QWidget(parent), id_(id), name_(name), length_(length), picture_(picture) {
        setFixedSize(kCardWidth, 200);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setAccessibleName(name);
        setToolTip(name);
        more_ = new QPushButton(this);
        more_->setObjectName("tool");
        more_->setFocusPolicy(Qt::TabFocus);
        more_->setIcon(theme::icon(theme::Icon::More, theme::kQuiet));
        more_->setAccessibleName("More for " + name);
        more_->setGeometry(kCardWidth - 38, 152, 30, 30);
    }
    QPushButton* moreButton() const { return more_; }
    const QString& id() const { return id_; }
    // "done" above 0 shows a thin progress line on the card.
    void setStatus(const QString& text, const QColor& colour, double done = 0) {
        if (text == status_ && colour == colour_ && done == done_) return;
        status_ = text;
        colour_ = colour;
        done_ = done;
        update();
    }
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

        const QString time = theme::timeText(length_).section('.', 0, 0);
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
                   p.fontMetrics().elidedText(name_, Qt::ElideRight, width() - 56));
        p.setFont(small);
        p.setPen(colour_);
        p.drawText(QRect(12, 167, width() - 56, 18), Qt::AlignVCenter, status_);
        if (done_ > 0) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, 150));
            p.drawRect(QRectF(0, 132, width(), 4));
            p.setBrush(theme::kAccent);
            p.drawRect(QRectF(0, 132, width() * done_, 4));
        }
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
    QString id_, name_;
    double length_;
    QImage picture_;
    QPushButton* more_;
    QString status_;
    QColor colour_;
    double done_ = 0;
};

HomePage::HomePage(Library* library, Queue* queue, Projects* projects, QWidget* parent)
    : QWidget(parent), library_(library), queue_(queue), projects_(projects) {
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
    auto* reels = new QPushButton(theme::icon(theme::Icon::Home), "  Home");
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
    auto* welcome = new QPushButton("Welcome page");
    welcome->setObjectName("without");
    welcome->setFocusPolicy(Qt::TabFocus);
    connect(welcome, &QPushButton::clicked, this, &HomePage::showWelcome);
    side->addWidget(welcome);
    side->addWidget(version);
    row->addWidget(sidebar);

    auto* main = new QVBoxLayout;
    main->setContentsMargins(28, 34, 28, 0);
    main->setSpacing(16);
    auto* title = new QLabel("Start creating");
    title->setObjectName("title");
    auto* startRow = new QHBoxLayout;
    startRow->setSpacing(16);
    newProject_ = new StartCard(theme::Icon::Plus, "New project", "Cut and join clips into one video", true);
    cleanReels_ = new StartCard(theme::Icon::Sparkle, "Clean reels", "Drop your reels here, or click to choose", false);
    connect(newProject_, &QPushButton::clicked, this, &HomePage::createProject);
    connect(cleanReels_, &QPushButton::clicked, this, &HomePage::chooseReels);
    startRow->addWidget(newProject_, 1);
    startRow->addWidget(cleanReels_, 1);
    auto* tabs = new QButtonGroup(this);
    projectsTab_ = new QPushButton;
    reelsTab_ = new QPushButton;
    for (QPushButton* tab : {projectsTab_, reelsTab_}) {
        tab->setObjectName("tab");
        tab->setCheckable(true);
        tab->setFocusPolicy(Qt::TabFocus);
        tab->setCursor(Qt::PointingHandCursor);
        tabs->addButton(tab);
    }
    (projects_->all().isEmpty() && !library_->reels().isEmpty() ? reelsTab_ : projectsTab_)->setChecked(true);
    connect(reelsTab_, &QPushButton::toggled, this, &HomePage::refresh);
    empty_ = new QLabel;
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
    main->addLayout(startRow);
    main->addSpacing(12);

    // What is being cleaned now, and afterwards how it went.
    banner_ = new QWidget;
    banner_->setObjectName("banner");
    banner_->setAttribute(Qt::WA_StyledBackground);
    auto* bannerColumn = new QVBoxLayout(banner_);
    bannerColumn->setContentsMargins(16, 12, 12, 12);
    bannerColumn->setSpacing(8);
    auto* bannerRow = new QHBoxLayout;
    bannerText_ = new QLabel;
    bannerText_->setWordWrap(true);
    bannerCancel_ = new QPushButton("Cancel all");
    bannerClose_ = new QPushButton("OK");
    for (QPushButton* button : {bannerCancel_, bannerClose_}) button->setFocusPolicy(Qt::TabFocus);
    bannerRow->addWidget(bannerText_, 1);
    bannerRow->addWidget(bannerCancel_);
    bannerRow->addWidget(bannerClose_);
    bannerProgress_ = new QProgressBar;
    bannerProgress_->setTextVisible(false);
    bannerProgress_->setRange(0, 1000);
    bannerColumn->addLayout(bannerRow);
    bannerColumn->addWidget(bannerProgress_);
    connect(bannerCancel_, &QPushButton::clicked, queue_, &Queue::cancelAll);
    connect(bannerClose_, &QPushButton::clicked, this, [this] {
        message_.clear();
        queue_->forget();
        refreshQueue();
    });
    main->addWidget(banner_);

    auto* heading = new QHBoxLayout;
    cleanAll_ = new QPushButton;
    cleanAll_->setObjectName("primary");
    cleanAll_->setToolTip("Cleans every reel that is not clean yet, one after another");
    downloadAll_ = new QPushButton;
    downloadAll_->setToolTip("Saves all clean reels in one folder");
    for (QPushButton* button : {cleanAll_, downloadAll_}) button->setFocusPolicy(Qt::TabFocus);
    connect(cleanAll_, &QPushButton::clicked, this, [this] {
        QStringList ids;
        // The oldest first, which is the order they were added in.
        for (const Reel& reel : library_->reels()) {
            if (!reel.isClean()) ids.prepend(reel.id);
        }
        message_.clear();
        queue_->add(ids);
    });
    connect(downloadAll_, &QPushButton::clicked, this, &HomePage::downloadAll);
    heading->setSpacing(22);
    heading->addWidget(projectsTab_);
    heading->addWidget(reelsTab_);
    heading->addStretch(1);
    heading->addWidget(downloadAll_);
    heading->addWidget(cleanAll_);
    main->addLayout(heading);
    main->addWidget(empty_);
    main->addWidget(scroll, 1);
    row->addLayout(main, 1);

    connect(library_, &Library::changed, this, &HomePage::refresh);
    connect(queue_, &Queue::changed, this, &HomePage::refreshQueue);
    // Projects change with every edit, so only catch up when this page is seen.
    connect(projects_, &Projects::changed, this, [this] {
        stale_ = !isVisible();
        if (!stale_) refresh();
    });
    refresh();
}

void HomePage::showReels() { reelsTab_->setChecked(true); }

void HomePage::showProjects() { projectsTab_->setChecked(true); }

void HomePage::addCard(Card* card, const std::function<void()>& open, const QString& removeText, const std::function<void()>& remove) {
    // Let the click finish first, because opening something changes the page.
    card->opened = [this, open] { QMetaObject::invokeMethod(this, open, Qt::QueuedConnection); };
    connect(card->moreButton(), &QPushButton::clicked, card, [this, card, open, removeText, remove] {
        auto* menu = new QMenu(card);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        // Let the menu close first, for the same reason.
        connect(menu->addAction("Open"), &QAction::triggered, this, open, Qt::QueuedConnection);
        connect(menu->addAction(removeText), &QAction::triggered, this, remove, Qt::QueuedConnection);
        QPushButton* const button = card->moreButton();
        menu->popup(button->mapToGlobal(QPoint(0, button->height())));
    });
    cards_.append(card);
}

void HomePage::refresh() {
    for (Card* card : cards_) {
        card->hide();
        card->deleteLater();
    }
    cards_.clear();
    if (reelsTab_->isChecked()) {
        for (const Reel& reel : library_->reels()) {
            const QString id = reel.id;
            addCard(new Card(id, reel.name(), reel.length(), library_->thumbnail(id), grid_), [this, id] { emit openReel(id); },
                    "Remove from StoryLab", [this, id] { emit removeReel(id); });
        }
        empty_->setText("The reels you add will appear here.");
    } else {
        for (const Project& project : projects_->all()) {
            const QString id = project.id;
            const QImage picture = project.content.clips.isEmpty() ? QImage() : library_->thumbnail(project.content.clips.first().reel);
            auto* card = new Card(id, project.name, project.length(), picture, grid_);
            const QDate day = project.changed.date(), today = QDate::currentDate();
            const QString when = day == today ? "today" : day == today.addDays(-1) ? "yesterday" : QLocale().toString(day, "MMM d");
            card->setStatus(QString(project.content.clips.size() == 1 ? "%1 clip · Changed %2" : "%1 clips · Changed %2").arg(project.content.clips.size()).arg(when), theme::kQuiet);
            addCard(card, [this, id] { emit openProject(id); }, "Delete project", [this, id] { emit removeProject(id); });
        }
        empty_->setText("The videos you make will appear here.");
    }
    projectsTab_->setText(QString("Projects  %1").arg(projects_->all().size()));
    reelsTab_->setText(QString("Reels  %1").arg(library_->reels().size()));
    empty_->setVisible(cards_.isEmpty());
    arrange();
    refreshQueue();
}

void HomePage::showMessage(const QString& text) {
    message_ = text;
    refreshQueue();
}

void HomePage::refreshQueue() {
    using Step = Queue::Step;
    int clean = 0, toClean = 0;
    for (const Reel& reel : library_->reels()) ++(reel.isClean() ? clean : toClean);
    const bool showing = reelsTab_->isChecked();
    for (Card* card : cards_) {
        const Reel* const found = showing ? library_->find(card->id()) : nullptr;
        if (!found) continue;
        const Reel& reel = *found;
        const Queue::Item* const item = queue_->find(reel.id);
        if (item && item->step == Step::Waiting) {
            card->setStatus("Waiting", theme::kQuiet);
        } else if (item && item->step == Step::Working) {
            card->setStatus(QString("Cleaning... %1%").arg(int(item->done * 100)), theme::kText, std::max(0.01, item->done));
        } else if (item && item->step == Step::Failed) {
            card->setStatus("Could not be cleaned", QColor(0xff, 0x8a, 0x80));
        } else if (item && item->step == Step::Nothing && !reel.isClean()) {
            card->setStatus("Nothing to clean", theme::kQuiet);
        } else {
            card->setStatus(reel.isClean() ? "Clean" : "Not cleaned yet", reel.isClean() ? theme::kGood : theme::kQuiet);
        }
    }
    const bool busy = queue_->isBusy();
    cleanAll_->setText(toClean > 1 ? QString("Clean all %1").arg(toClean) : QString("Clean all"));
    cleanAll_->setEnabled(toClean > 0 && !busy);
    downloadAll_->setText(clean > 1 ? QString("Download all %1").arg(clean) : QString("Download all"));
    downloadAll_->setEnabled(clean > 0 && !busy);
    cleanAll_->setVisible(showing && !cards_.isEmpty());
    downloadAll_->setVisible(showing && !cards_.isEmpty());

    const QVector<Queue::Item>& items = queue_->items();
    bannerProgress_->setVisible(busy);
    bannerCancel_->setVisible(busy);
    bannerClose_->setVisible(!busy);
    if (busy) {
        for (int i = 0; i < items.size(); ++i) {
            if (items[i].step != Step::Working) continue;
            bannerText_->setText(items.size() == 1 ? "Cleaning " + items[i].name
                                                   : QString("Cleaning %1 of %2: %3").arg(i + 1).arg(items.size()).arg(items[i].name));
        }
        bannerProgress_->setValue(int(queue_->done() * 1000));
    } else if (!message_.isEmpty()) {
        bannerText_->setText(message_);
    } else {
        QStringList parts, problems;
        const auto add = [&](Step step, const QString& text) {
            if (const int count = queue_->count(step)) parts << QString("%1 %2").arg(count).arg(text);
        };
        add(Step::Cleaned, "cleaned");
        add(Step::Nothing, "had nothing to clean");
        add(Step::Failed, "could not be cleaned");
        add(Step::Stopped, "stopped");
        for (const Queue::Item& item : items) {
            if (item.step == Step::Failed) problems << item.name + ": " + item.problem;
        }
        QString text = parts.join(", ") + ".";
        if (!problems.isEmpty()) text += "\n" + problems.join("\n");
        bannerText_->setText(text);
    }
    // The editor already says how one reel went.
    banner_->setVisible(busy || !message_.isEmpty() || items.size() > 1 || queue_->count(Step::Failed) > 0);
}

void HomePage::arrange() {
    const int available = std::max(kCardWidth, width() - 210 - 56 - 12);
    const int columns = std::max(1, (available + 16) / (kCardWidth + 16));
    for (int i = 0; i < cards_.size(); ++i) {
        layout_->addWidget(cards_[i], i / columns, i % columns);
        cards_[i]->show();
    }
}

void HomePage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (stale_) refresh();
    stale_ = false;
}

void HomePage::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    // Leave room for the cards below.
    for (QWidget* start : {newProject_, cleanReels_}) start->setFixedHeight(height() < 740 ? 130 : 170);
    arrange();
}
