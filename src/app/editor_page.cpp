#include "app/editor_page.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSlider>
#include <QStandardPaths>
#include <QStyle>
#include <QThreadPool>
#include <QVBoxLayout>
#include <cmath>
#include <initializer_list>
#include <limits>

#include "app/library.h"
#include "app/pictures.h"
#include "app/player.h"
#include "app/queue.h"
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

EditorPage::EditorPage(Library* library, Queue* queue, QWidget* parent)
    : QWidget(parent), library_(library), queue_(queue) {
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
    connect(queue_, &Queue::changed, this, &EditorPage::refreshPanel);
    connect(queue_, &Queue::ended, this, [this](const QString& id) {
        const Queue::Item* const item = queue_->find(id);
        if (id != id_ || !item || item->step != Queue::Step::Cleaned) return;
        open(id);
        player_->showClean(true);
        after_->setChecked(true);
        loadPictures();
    });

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
    connect(player_, &Player::drawn, this, [this](const storylab::Mark& mark) {
        changeMarks([&](std::vector<storylab::Mark>& marks) { marks.push_back(mark); });
    });
    return box;
}

QWidget* EditorPage::buildCleanPanel() {
    auto* box = panel();
    box->setFixedWidth(270);
    // In a low window the panel scrolls instead of squeezing everything together.
    auto* content = new QWidget;
    content->setObjectName("scrolled");
    auto* scroll = new QScrollArea;
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setAutoFillBackground(false);
    scroll->setFocusPolicy(Qt::NoFocus);
    auto* outside = new QVBoxLayout(box);
    outside->setContentsMargins(4, 4, 4, 4);
    outside->addWidget(scroll);
    auto* column = new QVBoxLayout(content);
    column->setContentsMargins(14, 14, 14, 14);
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
        connect(box2, &QCheckBox::toggled, this, &EditorPage::saveChoices);
    }

    method_ = new QComboBox;
    method_->addItem("Rebuild the picture");
    method_->addItem("Blur it");
    method_->addItem("Crop it away");
    method_->setItemData(0, "Brings back what is behind it. This usually looks best.", Qt::ToolTipRole);
    method_->setItemData(1, "Makes it unreadable, and leaves a soft patch.", Qt::ToolTipRole);
    method_->setItemData(2, "Cuts off the sides of the video it is on. Good for a mark near an edge.", Qt::ToolTipRole);
    method_->setAccessibleName("What to do with the watermark");
    method_->setFocusPolicy(Qt::TabFocus);
    byHand_ = new QPushButton;
    byHand_->setFocusPolicy(Qt::TabFocus);
    connect(byHand_, &QPushButton::clicked, this, [this] { setDrawing(!drawing_); });
    markHint_ = label("", "quiet");
    markHint_->setWordWrap(true);
    markRows_ = new QVBoxLayout;
    markRows_->setSpacing(4);
    column->addWidget(method_);
    column->addWidget(markHint_);
    column->addLayout(markRows_);
    column->addWidget(byHand_);
    connect(method_, &QComboBox::activated, this, &EditorPage::saveChoices);
    {
        const Choices& choices = library_->choices();
        const QSignalBlocker one(endCard_), two(watermark_);
        endCard_->setChecked(choices.cutEndCard);
        watermark_->setChecked(choices.removeWatermark);
        method_->setCurrentIndex(int(choices.method));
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
        queue_->cancel(id_);
        cancel_->setEnabled(false);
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
        saved_.clear();
        setDrawing(false);
        cleaning_.invalidate();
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
    refreshMarks();
    refreshPanel();
}

void EditorPage::leave() {
    player_->pause();
    setDrawing(false);
}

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
    const Reel* const reel = library_->find(id_);
    const Queue::Item* const item = queue_->find(id_);
    const bool busy = queue_->isBusyWith(id_), working = busy && item->step == Queue::Step::Working;
    const bool something = endCard_->isChecked() || watermark_->isChecked();
    const bool there = reel && QFile::exists(reel->original);
    for (QWidget* widget : std::initializer_list<QWidget*>{endCard_, watermark_}) widget->setEnabled(!busy);
    for (QWidget* widget : std::initializer_list<QWidget*>{method_, byHand_}) widget->setEnabled(!busy && watermark_->isChecked());
    clean_->setVisible(!busy);
    progress_->setVisible(busy);
    cancel_->setVisible(busy);
    if (!busy) cancel_->setEnabled(true);
    clean_->setEnabled(there && something && !drawing_);
    clean_->setText(reel && reel->isClean() ? "Clean again" : "Quick Clean");
    download_->setEnabled(reel && reel->isClean() && !busy);
    if (!reel) return;

    if (busy) {
        progress_->setValue(working ? int(item->done * 100) : 0);
        if (!working) {
            cleaning_.invalidate();
            say("Waiting for its turn.");
            return;
        }
        if (!cleaning_.isValid()) {
            cleaning_.start();
            startedAt_ = item->done;
        }
        if (!cancel_->isEnabled()) {
            say("Stopping...");
            return;
        }
        QString text = item->done < 0.15 ? "Looking for the watermark..." : QString("Cleaning... %1%").arg(int(item->done * 100));
        const double since = item->done - startedAt_;
        if (since > 0.15) {
            const int left = int(cleaning_.elapsed() / 1000.0 * (1 - item->done) / since) + 1;
            text += left < 60 ? QString("\nAbout %1 seconds left").arg((left + 4) / 5 * 5) : QString("\nAbout %1 minutes left").arg((left + 59) / 60);
        }
        say(text);
        return;
    }
    cleaning_.invalidate();
    if (!there) {
        say("The original file was moved or deleted.", "problem");
    } else if (!saved_.isEmpty()) {
        say(saved_, "good");
    } else if (item && item->step == Queue::Step::Failed) {
        say(item->problem, "problem");
    } else if (item && item->step == Queue::Step::Nothing) {
        say("Nothing to clean was found in this reel. If you can see a watermark, mark it by hand.");
    } else if (item && item->step == Queue::Step::Stopped) {
        say("Stopped.");
    } else if (!something) {
        say("Choose at least one thing to clean.");
    } else if (reel->isClean()) {
        QStringList done;
        done << (reel->secondsCut > 0 ? QString("✓ Cut %1 seconds of end card").arg(reel->secondsCut, 0, 'f', 1)
                                      : QString("– No end card was cut"));
        done << (reel->watermarkRemoved ? "✓ Removed the watermark" : "– No watermark was removed");
        say(done.join("\n"), "good");
    } else {
        say("");
    }
}

void EditorPage::saveChoices() {
    Choices choices = library_->choices();
    choices.cutEndCard = endCard_->isChecked();
    choices.removeWatermark = watermark_->isChecked();
    choices.method = storylab::Method(method_->currentIndex());
    library_->setChoices(choices);
    if (!choices.removeWatermark) setDrawing(false);
    refreshMarks();
    refreshPanel();
}

void EditorPage::setDrawing(bool drawing) {
    drawing_ = drawing;
    if (drawing) before_->setChecked(true);  // the watermark is only on the original
    player_->setDrawing(drawing);
    refreshMarks();
    refreshPanel();
}

void EditorPage::changeMarks(const std::function<void(std::vector<storylab::Mark>&)>& change) {
    const Reel* const reel = library_->find(id_);
    if (!reel) return;
    std::vector<storylab::Mark> marks = reel->marks;
    change(marks);
    library_->setMarks(id_, marks);
    refreshMarks();
}

// One row for every box, with a menu to say when it is used.
void EditorPage::refreshMarks() {
    while (QLayoutItem* const row = markRows_->takeAt(0)) {
        if (row->widget()) {
            row->widget()->hide();
            row->widget()->deleteLater();
        }
        delete row;
    }
    const Reel* const reel = library_->find(id_);
    const std::vector<storylab::Mark> marks = reel && watermark_->isChecked() ? reel->marks : std::vector<storylab::Mark>();
    player_->setMarks(marks);
    byHand_->setText(drawing_ ? "Done" : marks.empty() ? "Mark it by hand" : "Change the boxes");
    markHint_->setVisible(drawing_ || !marks.empty());
    markHint_->setText(!drawing_ ? "Only what is in your boxes is removed:"
                       : marks.empty() ? "Draw a box around the watermark on the video."
                                       : "If it jumps, draw a box for each place, and use ⋯ to say when.");
    for (size_t i = 0; i < marks.size(); ++i) {
        const storylab::Mark& mark = marks[i];
        const bool open = !std::isfinite(mark.to);
        const QString when = mark.from <= 0 && open ? QString("whole reel")
                             : open                 ? "from " + theme::timeText(mark.from)
                                    : theme::timeText(mark.from) + " to " + theme::timeText(mark.to);
        auto* row = new QPushButton(QString("Box %1: %2   ⋯").arg(i + 1).arg(when));
        row->setObjectName("row");
        row->setFocusPolicy(Qt::TabFocus);
        auto* menu = new QMenu(row);
        const auto item = [&](const QString& text, const std::function<void(std::vector<storylab::Mark>&, double)>& change) {
            connect(menu->addAction(text), &QAction::triggered, this, [this, change] {
                const double now = player_->position();
                // Let the menu close first, because this replaces its button.
                QMetaObject::invokeMethod(this, [this, change, now] {
                    changeMarks([&](std::vector<storylab::Mark>& list) { change(list, now); });
                }, Qt::QueuedConnection);
            });
        };
        item("Starts at this moment", [i](std::vector<storylab::Mark>& list, double now) {
            list[i].from = now;
            if (list[i].to <= now) list[i].to = std::numeric_limits<double>::infinity();
        });
        item("Ends at this moment", [i](std::vector<storylab::Mark>& list, double now) {
            if (now <= 0) return;
            list[i].to = now;
            if (list[i].from >= now) list[i].from = 0;
        });
        item("Use for the whole reel", [i](std::vector<storylab::Mark>& list, double) {
            list[i].from = 0;
            list[i].to = std::numeric_limits<double>::infinity();
        });
        menu->addSeparator();
        item("Remove this box", [i](std::vector<storylab::Mark>& list, double) { list.erase(list.begin() + long(i)); });
        connect(row, &QPushButton::clicked, menu, [row, menu] { menu->popup(row->mapToGlobal(QPoint(0, row->height()))); });
        markRows_->addWidget(row);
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
    if (!library_->find(id_) || queue_->isBusyWith(id_)) return;
    player_->pause();
    saved_.clear();
    queue_->add({id_});
}

void EditorPage::download() {
    const Reel* reel = library_->find(id_);
    if (!reel || !reel->isClean()) return;
    const QString file = QFileDialog::getSaveFileName(this, "Download the clean reel",
                                                      library_->freeName(id_, library_->choices().downloadFolder));
    if (file.isEmpty()) return;
    const QString problem = library_->saveClean(id_, file);
    if (!problem.isEmpty()) {
        say(problem, "problem");
        return;
    }
    Choices choices = library_->choices();
    choices.downloadFolder = QFileInfo(file).absolutePath();
    library_->setChoices(choices);
    saved_ = "✓ Saved as " + QFileInfo(file).fileName();
    refreshPanel();
}
