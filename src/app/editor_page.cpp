#include "app/editor_page.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QSlider>
#include <QStandardPaths>
#include <QStyle>
#include <QThreadPool>
#include <QVBoxLayout>

#include "app/cleaner.h"
#include "app/library.h"
#include "app/pictures.h"
#include "app/player.h"
#include "app/theme.h"
#include "app/timeline.h"

using theme::Icon;

namespace {

QWidget* panel(const char* name = "panel") {
    auto* widget = new QWidget;
    widget->setObjectName(name);
    widget->setAttribute(Qt::WA_StyledBackground);
    return widget;
}

QPushButton* toolButton(Icon icon, const QString& tip, int size = 20) {
    auto* button = new QPushButton;
    button->setObjectName("tool");
    button->setIcon(theme::icon(icon));
    button->setIconSize({size, size});
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    button->setFocusPolicy(Qt::TabFocus);
    return button;
}

QLabel* label(const QString& text, const char* name) {
    auto* result = new QLabel(text);
    result->setObjectName(name);
    return result;
}

QPixmap smallPicture(const QImage& image) {
    QPixmap pixmap(108, 108);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath shape;
    shape.addRoundedRect(QRectF(0, 0, 54, 54), 6, 6);
    p.setClipPath(shape);
    p.fillRect(QRect(0, 0, 54, 54), Qt::black);
    if (!image.isNull()) {
        const QSizeF size = QSizeF(image.size()).scaled(54, 54, Qt::KeepAspectRatioByExpanding);
        p.drawImage(QRectF(QPointF((54 - size.width()) / 2, (54 - size.height()) / 2), size), image);
    }
    return pixmap;
}

}  // namespace

EditorPage::EditorPage(Library* library, Cleaner* cleaner, QWidget* parent)
    : QWidget(parent), library_(library), cleaner_(cleaner) {
    setObjectName("page");
    setAttribute(Qt::WA_StyledBackground);
    auto* all = new QVBoxLayout(this);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(0);
    all->addWidget(buildTopBar());
    auto* middle = new QHBoxLayout;
    middle->setContentsMargins(8, 0, 8, 8);
    middle->setSpacing(6);
    middle->addWidget(buildMedia());
    middle->addWidget(buildPreview(), 1);
    middle->addWidget(buildCleanPanel());
    all->addLayout(middle, 1);
    all->addWidget(buildTimeline());

    connect(library_, &Library::changed, this, &EditorPage::refreshList);
    connect(cleaner_, &Cleaner::progress, this, [this](const QString& id, double done) {
        if (id != id_) return;
        progress_->setValue(int(done * 100));
        QString text = done < 0.15 ? "Looking for the watermark..." : QString("Cleaning... %1%").arg(int(done * 100));
        if (done > 0.25) {
            const int left = int(cleaning_.elapsed() / 1000.0 * (1 - done) / done) + 1;
            text += left < 60 ? QString("\nAbout %1 seconds left").arg((left + 4) / 5 * 5) : QString("\nAbout %1 minutes left").arg((left + 59) / 60);
        }
        say(text);
    });
    connect(cleaner_, &Cleaner::finished, this,
            [this](const QString& id, const QString& output, double cut, bool removed) {
                library_->setClean(id, output, cut, removed);
                if (id == id_) {
                    open(id);
                    player_->showClean(true);
                    after_->setChecked(true);
                    loadPictures();
                }
                refreshPanel();
            });
    const auto endWith = [this](const QString& id, const QString& text, const char* kind) {
        refreshPanel();
        if (id == id_) say(text, kind);
    };
    connect(cleaner_, &Cleaner::nothingToClean, this, [endWith](const QString& id) {
        endWith(id, "Nothing to clean was found in this reel.", "quiet");
    });
    connect(cleaner_, &Cleaner::cancelled, this, [endWith](const QString& id) { endWith(id, "Stopped.", "quiet"); });
    connect(cleaner_, &Cleaner::failed, this,
            [endWith](const QString& id, const QString& problem) { endWith(id, problem, "problem"); });

    const auto key = [this](const QKeySequence& keys, auto action) {
        auto* shortcut = new QShortcut(keys, this);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this, action);
    };
    key(Qt::Key_Space, [this] { player_->togglePlay(); });
    key(Qt::Key_Left, [this] { player_->step(-1); });
    key(Qt::Key_Right, [this] { player_->step(1); });
    refreshList();
}

QWidget* EditorPage::buildTopBar() {
    auto* bar = new QWidget;
    auto* row = new QHBoxLayout(bar);
    row->setContentsMargins(10, 8, 10, 8);
    auto* home = toolButton(Icon::Back, "Back to your reels");
    connect(home, &QPushButton::clicked, this, &EditorPage::back);
    title_ = label("", "heading");
    title_->setAlignment(Qt::AlignCenter);
    title_->setMinimumWidth(50);
    download_ = new QPushButton(theme::icon(Icon::Download), " Download");
    download_->setObjectName("primary");
    download_->setFocusPolicy(Qt::TabFocus);
    download_->setIconSize({18, 18});
    connect(download_, &QPushButton::clicked, this, &EditorPage::download);
    row->addWidget(home);
    row->addWidget(title_, 1);
    row->addWidget(download_);
    return bar;
}

QWidget* EditorPage::buildMedia() {
    auto* box = panel();
    box->setFixedWidth(250);
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(10, 12, 10, 10);
    auto* top = new QHBoxLayout;
    top->addWidget(label("Reels", "heading"), 1);
    auto* add = toolButton(Icon::Plus, "Add reels");
    connect(add, &QPushButton::clicked, this, &EditorPage::chooseReels);
    top->addWidget(add);
    column->addLayout(top);
    list_ = new QListWidget;
    list_->setIconSize({54, 54});
    list_->setTextElideMode(Qt::ElideRight);
    list_->setWordWrap(false);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setAccessibleName("Your reels");
    list_->setFocusPolicy(Qt::TabFocus);
    connect(list_, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) {
        if (item && item->data(Qt::UserRole).toString() != id_) open(item->data(Qt::UserRole).toString());
    });
    column->addWidget(list_, 1);
    return box;
}

QWidget* EditorPage::buildPreview() {
    auto* box = panel("videoArea");
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(10, 10, 10, 8);
    player_ = new Player;
    column->addWidget(player_, 1);

    auto* row = new QHBoxLayout;
    time_ = label("0:00.0 / 0:00.0", "quiet");
    time_->setMinimumWidth(130);
    auto* backward = toolButton(Icon::StepBack, "One frame back (left arrow)");
    play_ = toolButton(Icon::Play, "Play or pause (space)", 26);
    auto* forward = toolButton(Icon::StepForward, "One frame on (right arrow)");
    connect(backward, &QPushButton::clicked, this, [this] { player_->step(-1); });
    connect(forward, &QPushButton::clicked, this, [this] { player_->step(1); });
    connect(play_, &QPushButton::clicked, this, [this] { player_->togglePlay(); });

    auto* segments = panel("segments");
    auto* two = new QHBoxLayout(segments);
    two->setContentsMargins(3, 3, 3, 3);
    two->setSpacing(2);
    auto* group = new QButtonGroup(this);
    const auto segment = [&](const QString& text, const QString& tip) {
        auto* button = new QPushButton(text);
        button->setObjectName("segment");
        button->setCheckable(true);
        button->setFocusPolicy(Qt::TabFocus);
        button->setToolTip(tip);
        group->addButton(button);
        two->addWidget(button);
        return button;
    };
    before_ = segment("Before", "Show the original");
    after_ = segment("After", "Show the clean reel");
    connect(after_, &QPushButton::toggled, this, [this](bool on) {
        player_->showClean(on);
        loadPictures();
    });

    row->addWidget(time_);
    row->addStretch(1);
    row->addWidget(backward);
    row->addWidget(play_);
    row->addWidget(forward);
    row->addStretch(1);
    row->addWidget(segments);
    column->addLayout(row);

    const auto showTime = [this] {
        time_->setText(theme::timeText(player_->position()) + " / " + theme::timeText(player_->duration()));
    };
    connect(player_, &Player::playingChanged, this,
            [this](bool playing) { play_->setIcon(theme::icon(playing ? Icon::Pause : Icon::Play)); });
    connect(player_, &Player::positionChanged, this, [this, showTime](double seconds) {
        timeline_->setPosition(seconds);
        showTime();
    });
    connect(player_, &Player::durationChanged, this, [this, showTime](double seconds) {
        timeline_->setDuration(seconds);
        showTime();
    });
    return box;
}

QWidget* EditorPage::buildCleanPanel() {
    auto* box = panel();
    box->setFixedWidth(270);
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(18, 18, 18, 18);
    column->setSpacing(14);
    auto* title = new QHBoxLayout;
    auto* picture = new QLabel;
    picture->setPixmap(theme::icon(Icon::Sparkle, QColor(0x8c, 0x7a, 0xff)).pixmap(20, 20));
    title->addWidget(picture);
    title->addWidget(label("Quick Clean", "heading"), 1);
    column->addLayout(title);
    auto* about = label("Takes off what Instagram added, and leaves just the video.", "quiet");
    about->setWordWrap(true);
    column->addWidget(about);
    column->addSpacing(4);
    endCard_ = new QCheckBox("Cut the end card");
    watermark_ = new QCheckBox("Remove the watermark");
    for (QCheckBox* box2 : {endCard_, watermark_}) {
        box2->setChecked(true);
        box2->setFocusPolicy(Qt::TabFocus);
        column->addWidget(box2);
        connect(box2, &QCheckBox::toggled, this, &EditorPage::refreshPanel);
    }
    column->addSpacing(6);
    clean_ = new QPushButton("Quick Clean");
    clean_->setFocusPolicy(Qt::TabFocus);
    clean_->setObjectName("primary");
    clean_->setMinimumHeight(42);
    connect(clean_, &QPushButton::clicked, this, &EditorPage::quickClean);
    cancel_ = new QPushButton("Cancel");
    cancel_->setFocusPolicy(Qt::TabFocus);
    connect(cancel_, &QPushButton::clicked, this, [this] {
        cleaner_->cancel();
        cancel_->setEnabled(false);
        say("Stopping...");
    });
    progress_ = new QProgressBar;
    progress_->setTextVisible(false);
    progress_->setRange(0, 100);
    message_ = label("", "quiet");
    message_->setWordWrap(true);
    column->addWidget(clean_);
    column->addWidget(progress_);
    column->addWidget(cancel_);
    column->addWidget(message_);
    column->addStretch(1);
    auto* promise = label("Your original is never changed.", "quiet");
    promise->setWordWrap(true);
    column->addWidget(promise);
    return box;
}

QWidget* EditorPage::buildTimeline() {
    auto* box = panel("timeline");
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(0, 6, 0, 8);
    column->setSpacing(0);
    auto* row = new QHBoxLayout;
    row->setContentsMargins(14, 0, 14, 0);
    row->addWidget(label("Timeline", "quiet"), 1);
    row->addWidget(label("Zoom", "quiet"));
    row->addSpacing(8);
    auto* zoom = new QSlider(Qt::Horizontal);
    zoom->setRange(20, 200);
    zoom->setValue(70);
    zoom->setFixedWidth(110);
    zoom->setFocusPolicy(Qt::TabFocus);
    zoom->setAccessibleName("Zoom the timeline");
    row->addWidget(zoom);
    column->addLayout(row);
    timeline_ = new Timeline;
    column->addWidget(timeline_);
    connect(zoom, &QSlider::valueChanged, timeline_, [this](int value) { timeline_->setZoom(value); });
    connect(timeline_, &Timeline::dragged, this, [this](double seconds) {
        player_->pause();
        player_->seek(seconds);
    });
    return box;
}

void EditorPage::open(const QString& id) {
    const Reel* reel = library_->find(id);
    if (!reel) return;
    const bool another = id != id_;
    id_ = id;
    title_->setText(reel->name());
    if (another) {
        player_->close();
        timeline_->setPictures({});
        say("");
    }
    player_->open(reel->original, reel->clean);
    before_->setEnabled(reel->isClean());
    after_->setEnabled(reel->isClean());
    if (another) {
        (reel->isClean() ? after_ : before_)->setChecked(true);
        player_->showClean(reel->isClean());
        loadPictures();
    }
    for (int i = 0; i < list_->count(); ++i) {
        if (list_->item(i)->data(Qt::UserRole).toString() == id) list_->setCurrentRow(i);
    }
    if (!QFile::exists(reel->original)) say("The original file was moved or deleted.", "problem");
    refreshPanel();
}

void EditorPage::leave() { player_->pause(); }

void EditorPage::forget(const QString& id) {
    if (id != id_) return;
    player_->close();
    timeline_->setPictures({});
    id_.clear();
}

void EditorPage::refreshList() {
    const QSignalBlocker quiet(list_);
    list_->clear();
    for (const Reel& reel : library_->reels()) {
        auto* item = new QListWidgetItem(QIcon(smallPicture(library_->thumbnail(reel.id))),
                                         reel.name() + "\n" + (reel.isClean() ? "Clean" : "Not cleaned yet"));
        item->setData(Qt::UserRole, reel.id);
        item->setToolTip(reel.name());
        list_->addItem(item);
        if (reel.id == id_) list_->setCurrentItem(item);
    }
}

void EditorPage::refreshPanel() {
    const Reel* reel = library_->find(id_);
    const bool mine = cleaner_->isBusy() && cleaner_->current() == id_;
    const bool other = cleaner_->isBusy() && !mine;
    const bool something = endCard_->isChecked() || watermark_->isChecked();
    endCard_->setEnabled(!mine);
    watermark_->setEnabled(!mine);
    clean_->setVisible(!mine);
    progress_->setVisible(mine);
    cancel_->setVisible(mine);
    cancel_->setEnabled(mine);
    clean_->setEnabled(reel && !other && something && QFile::exists(reel->original));
    clean_->setText(reel && reel->isClean() ? "Clean again" : "Quick Clean");
    download_->setEnabled(reel && reel->isClean() && !mine);
    if (!reel || mine) return;
    if (other) {
        say("Another reel is being cleaned. This one can go next.");
    } else if (reel->isClean()) {
        QStringList done;
        done << (reel->secondsCut > 0 ? QString("✓ Cut %1 seconds of end card").arg(reel->secondsCut, 0, 'f', 1)
                                      : QString("– No end card was cut"));
        done << (reel->watermarkRemoved ? "✓ Removed the watermark" : "– No watermark was removed");
        say(done.join("\n"), "good");
    } else if (!something) {
        say("Choose at least one thing to clean.");
    } else if (message_->objectName() != "problem") {
        say("");
    }
}

void EditorPage::say(const QString& text, const char* kind) {
    message_->setText(text);
    if (message_->objectName() == kind) return;
    message_->setObjectName(kind);
    message_->style()->unpolish(message_);
    message_->style()->polish(message_);
}

void EditorPage::loadPictures() {
    const Reel* reel = library_->find(id_);
    if (!reel) return;
    const QString file = player_->isShowingClean() ? reel->clean : reel->original;
    const int request = ++pictureRequest_;
    QPointer<EditorPage> self(this);
    QThreadPool::globalInstance()->start([self, file, request] {
        const QVector<QImage> images = pictures::strip(file, Timeline::kPicturesPerSecond, Timeline::kStripHeight * 2);
        QMetaObject::invokeMethod(qApp, [self, images, request] {
            if (self && self->pictureRequest_ == request) self->timeline_->setPictures(images);
        }, Qt::QueuedConnection);
    });
}

void EditorPage::quickClean() {
    const Reel* reel = library_->find(id_);
    if (!reel || cleaner_->isBusy()) return;
    player_->pause();
    progress_->setValue(0);
    cleaning_.start();
    say("Looking for the end card...");
    cleaner_->start(id_, reel->original, library_->placeForClean(id_), endCard_->isChecked(), watermark_->isChecked());
    refreshPanel();
}

void EditorPage::download() {
    const Reel* reel = library_->find(id_);
    if (!reel || !reel->isClean()) return;
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const QString ending = QFileInfo(reel->clean).suffix();
    const QString base = folder + "/" + reel->name() + "_clean";
    QString suggestion = base + "." + ending;
    for (int n = 2; QFile::exists(suggestion); ++n) suggestion = QString("%1_%2.%3").arg(base).arg(n).arg(ending);
    const QString file = QFileDialog::getSaveFileName(this, "Download the clean reel", suggestion);
    if (file.isEmpty()) return;
    const QString problem = saveTo(file);
    if (problem.isEmpty()) {
        say("✓ Saved as " + QFileInfo(file).fileName(), "good");
    } else {
        say(problem, "problem");
    }
}

QString EditorPage::saveTo(const QString& file) const {
    const Reel* reel = library_->find(id_);
    if (!reel || !reel->isClean()) return "There is no clean reel to save yet.";
    const QFileInfo target(file);
    if (target.exists() && (target == QFileInfo(reel->original) || target == QFileInfo(reel->clean))) {
        return "That is your original. Please choose another name, so it stays safe.";
    }
    // The person already agreed in the dialog if this replaces a file. Copy
    // beside it first, so the old one is only replaced by a complete new one.
    const QString part = target.absolutePath() + "/." + target.fileName() + ".part";
    QFile::remove(part);
    if (!QFile::copy(reel->clean, part)) return "Could not save there. Is there enough space, and may StoryLab write there?";
    if (target.exists() && !QFile::remove(file)) {
        QFile::remove(part);
        return "Could not replace that file.";
    }
    if (!QFile::rename(part, file)) {
        QFile::remove(part);
        return "Could not save there.";
    }
    return {};
}
