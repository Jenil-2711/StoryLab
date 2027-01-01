#include "app/project_page.h"

#include <QApplication>
#include <QButtonGroup>
#include <QDir>
#include <QDrag>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QMouseEvent>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QSlider>
#include <QStyle>
#include <QThreadPool>
#include <QVBoxLayout>
#include <algorithm>

#include "app/clip_timeline.h"
#include "app/exporter.h"
#include "app/library.h"
#include "app/pictures.h"
#include "app/stage.h"
#include "app/theme.h"

using theme::Icon;

namespace {

QWidget* panel(const char* name = "panel") {
    auto* widget = new QWidget;
    widget->setObjectName(name);
    widget->setAttribute(Qt::WA_StyledBackground);
    return widget;
}

QLabel* label(const QString& text, const char* name) {
    auto* result = new QLabel(text);
    result->setObjectName(name);
    return result;
}

QPushButton* button(const char* name, Icon icon, const QString& text, const QString& tip, int size = 18) {
    auto* result = new QPushButton(theme::icon(icon), text);
    result->setObjectName(name);
    result->setIconSize({size, size});
    result->setToolTip(tip);
    result->setAccessibleName(tip);
    result->setFocusPolicy(Qt::TabFocus);
    return result;
}

// One reel in the list. Drag it onto the timeline, or press its +.
class ReelRow : public QWidget {
public:
    ReelRow(const Reel& reel, const QImage& picture, std::function<void()> add) : id_(reel.id), add_(std::move(add)) {
        auto* row = new QHBoxLayout(this);
        row->setContentsMargins(0, 5, 2, 5);
        row->setSpacing(10);
        auto* small = new QLabel;
        picture_ = theme::rounded(picture, 54);
        small->setPixmap(picture_);
        auto* words = new QVBoxLayout;
        words->setSpacing(3);
        auto* name = new QLabel;
        name->setText(name->fontMetrics().elidedText(reel.name(), Qt::ElideRight, 118));
        words->addStretch();
        words->addWidget(name);
        words->addWidget(label(reel.isClean() ? "Clean" : "Not cleaned yet", reel.isClean() ? "good" : "quiet"));
        words->addStretch();
        plus_ = button("round", Icon::Plus, {}, "Add " + reel.name() + " to the timeline", 16);
        plus_->setFixedSize(24, 24);
        connect(plus_, &QPushButton::clicked, this, [this] { add_(); });
        row->addWidget(small);
        row->addLayout(words, 1);
        row->addWidget(plus_);
        setToolTip(reel.name());
        setCursor(Qt::OpenHandCursor);
    }

protected:
    void mousePressEvent(QMouseEvent* event) override { pressed_ = event->position(); }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (!(event->buttons() & Qt::LeftButton) || (event->position() - pressed_).manhattanLength() < 8) return;
        auto* drag = new QDrag(this);
        auto* data = new QMimeData;
        data->setData(ClipTimeline::kReelMime, id_.toUtf8());
        drag->setMimeData(data);
        drag->setPixmap(picture_);
        drag->setHotSpot({27, 27});
        drag->exec(Qt::CopyAction);
    }
    void mouseDoubleClickEvent(QMouseEvent*) override { add_(); }

private:
    QString id_;
    std::function<void()> add_;
    QPixmap picture_;
    QPushButton* plus_;
    QPointF pressed_;
};

}  // namespace

ProjectPage::ProjectPage(Library* library, Projects* projects, QWidget* parent)
    : QWidget(parent), library_(library), projects_(projects), exporter_(new Exporter(this)) {
    setObjectName("page");
    setAttribute(Qt::WA_StyledBackground);
    auto* all = new QVBoxLayout(this);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(0);
    all->addWidget(buildTopBar());
    auto* middle = new QHBoxLayout;
    middle->setContentsMargins(8, 0, 8, 8);
    middle->setSpacing(6);
    middle->addWidget(buildReels());
    middle->addWidget(buildStage(), 1);
    middle->addWidget(buildPanel());
    all->addLayout(middle, 1);
    all->addWidget(buildTimeline());

    connect(stage_, &Stage::positionChanged, this, [this](double seconds) {
        timeline_->setPosition(seconds);
        showTime();
    });
    connect(stage_, &Stage::playingChanged, this, [this](bool playing) { play_->setIcon(theme::icon(playing ? Icon::Pause : Icon::Play)); });
    connect(timeline_, &ClipTimeline::scrolled, this, [this](double seconds) {
        stage_->pause();
        stage_->seek(seconds);
    });
    connect(timeline_, &ClipTimeline::chose, this, &ProjectPage::refreshPanel);
    connect(timeline_, &ClipTimeline::cutPressed, this, &ProjectPage::split);
    connect(timeline_, &ClipTimeline::reelDropped, this, &ProjectPage::addReel);
    connect(timeline_, &ClipTimeline::moved, this, [this](int from, int to) {
        edit_.move(from, to);
        timeline_->choose(to);
        changed(edit_.startOf(to));
    });
    connect(timeline_, &ClipTimeline::trimStarted, this, [this] {
        stage_->pause();
        edit_.beginTrim();
    });
    connect(timeline_, &ClipTimeline::trimmed, this, [this](int index, double start, double end) {
        const ProjectClip before = edit_.clips()[index];
        const Reel* const reel = library_->find(before.reel);
        edit_.trim(index, start, end, reel ? reel->length() : before.end);
        const ProjectClip& now = edit_.clips()[index];
        timeline_->setClips(edit_.clips());
        // Show the picture at the end that moves, because that is what matters.
        if (const auto clip = resolve(now)) {
            stage_->peek(*clip, now.start != before.start ? now.start : std::max(now.start, now.end - 1.0 / storylab::kExportRate));
        }
        refreshPanel();
    });
    connect(timeline_, &ClipTimeline::trimEnded, this, [this] {
        const int index = timeline_->chosen();
        // Stay inside the clip that was trimmed.
        const double start = edit_.startOf(index), length = index >= 0 ? edit_.clips()[index].length() : 0;
        changed(std::clamp(stage_->position(), start, std::max(start, start + length - 1.0 / storylab::kExportRate)));
    });
    connect(library_, &Library::changed, this, [this] {
        if (id_.isEmpty()) return;
        refreshReels();
        changed();  // a reel may have been cleaned, and then its file is another one
    });
    connect(exporter_, &Exporter::progress, this, [this](double done) {
        progress_->setValue(int(done * 100));
        QString text = QString("Exporting... %1%").arg(int(done * 100));
        if (done > 0.15) {
            const int left = int(exporting_.elapsed() / 1000.0 * (1 - done) / done) + 1;
            text += left < 60 ? QString("\nAbout %1 seconds left").arg((left + 4) / 5 * 5) : QString("\nAbout %1 minutes left").arg((left + 59) / 60);
        }
        if (cancel_->isEnabled()) say(text);
    });
    connect(exporter_, &Exporter::ended, this, [this](const QString& output, const QString& problem, bool stopped) {
        refreshPanel();
        if (stopped) say("Stopped.");
        else if (!problem.isEmpty()) say(problem, "problem");
        else say("✓ Saved as " + QFileInfo(output).fileName(), "good");
    });

    const auto key = [this](const QKeySequence& keys, auto action) {
        auto* shortcut = new QShortcut(keys, this);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this, action);
    };
    key(Qt::Key_Space, [this] { stage_->togglePlay(); });
    key(Qt::Key_Left, [this] { stage_->pause(); stage_->seek(stage_->position() - 1.0 / storylab::kExportRate); });
    key(Qt::Key_Right, [this] { stage_->pause(); stage_->seek(stage_->position() + 1.0 / storylab::kExportRate); });
    key(Qt::Key_S, [this] { split(); });
    key(Qt::Key_Delete, [this] { removeClip(); });
    key(Qt::Key_Backspace, [this] { removeClip(); });
    key(QKeySequence::Undo, [this] { undo(); });
    key(QKeySequence::Redo, [this] { redo(); });
}

QWidget* ProjectPage::buildTopBar() {
    auto* bar = new QWidget;
    auto* row = new QGridLayout(bar);
    row->setContentsMargins(10, 8, 10, 8);
    row->setColumnStretch(0, 1);
    row->setColumnStretch(2, 1);
    auto* left = new QHBoxLayout;
    auto* home = button("tool", Icon::Back, {}, "Back to your projects", 20);
    connect(home, &QPushButton::clicked, this, &ProjectPage::back);
    saved_ = label("Auto saved", "quiet");
    left->addWidget(home);
    left->addWidget(saved_);
    left->addStretch();
    name_ = new QLineEdit;
    name_->setObjectName("name");
    name_->setAlignment(Qt::AlignCenter);
    name_->setFixedWidth(300);
    name_->setMaxLength(60);
    name_->setFocusPolicy(Qt::ClickFocus);
    name_->setToolTip("Click to change the name");
    name_->setAccessibleName("Name of the project");
    connect(name_, &QLineEdit::editingFinished, this, [this] {
        projects_->rename(id_, name_->text());
        if (const Project* project = projects_->find(id_)) name_->setText(project->name);
    });
    connect(name_, &QLineEdit::returnPressed, this, [this] { setFocus(); });
    export_ = button("primary", Icon::Export, " Export", "Save the finished video");
    connect(export_, &QPushButton::clicked, this, &ProjectPage::chooseExport);
    row->addLayout(left, 0, 0);
    row->addWidget(name_, 0, 1);
    row->addWidget(export_, 0, 2, Qt::AlignRight);
    return bar;
}

QWidget* ProjectPage::buildReels() {
    auto* box = panel();
    box->setFixedWidth(250);
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(10, 12, 10, 10);
    auto* top = new QHBoxLayout;
    top->addWidget(label("Reels", "heading"), 1);
    auto* add = button("tool", Icon::Plus, {}, "Add reels", 20);
    connect(add, &QPushButton::clicked, this, &ProjectPage::chooseReels);
    top->addWidget(add);
    column->addLayout(top);
    auto* hint = label("Drag a reel onto the timeline, or press + on it.", "quiet");
    hint->setWordWrap(true);
    column->addWidget(hint);
    list_ = new QListWidget;
    list_->setSelectionMode(QAbstractItemView::NoSelection);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->setFocusPolicy(Qt::NoFocus);
    column->addWidget(list_, 1);
    return box;
}

QWidget* ProjectPage::buildStage() {
    auto* box = panel("videoArea");
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(10, 10, 10, 8);
    stage_ = new Stage;
    column->addWidget(stage_, 1);
    auto* row = new QGridLayout;
    row->setColumnStretch(0, 1);
    row->setColumnStretch(2, 1);
    time_ = label("", "quiet");
    auto* controls = new QHBoxLayout;
    auto* backward = button("tool", Icon::StepBack, {}, "One frame back (left arrow)", 20);
    play_ = button("tool", Icon::Play, {}, "Play or pause (space)", 26);
    auto* forward = button("tool", Icon::StepForward, {}, "One frame on (right arrow)", 20);
    const auto step = [this](int frames) {
        stage_->pause();
        stage_->seek(stage_->position() + double(frames) / storylab::kExportRate);
    };
    connect(backward, &QPushButton::clicked, this, [step] { step(-1); });
    connect(forward, &QPushButton::clicked, this, [step] { step(1); });
    connect(play_, &QPushButton::clicked, this, [this] { stage_->togglePlay(); });
    controls->addWidget(backward);
    controls->addWidget(play_);
    controls->addWidget(forward);
    row->addWidget(time_, 0, 0);
    row->addLayout(controls, 0, 1);
    row->addWidget(label(QString("%1 × %2").arg(storylab::kExportWidth).arg(storylab::kExportHeight), "quiet"), 0, 2, Qt::AlignRight);
    column->addLayout(row);
    return box;
}

QWidget* ProjectPage::buildPanel() {
    auto* box = panel();
    box->setFixedWidth(270);
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(18, 18, 18, 18);
    column->setSpacing(14);

    clipBox_ = new QWidget;
    auto* clip = new QVBoxLayout(clipBox_);
    clip->setContentsMargins(0, 0, 0, 0);
    clip->setSpacing(12);
    auto* title = new QHBoxLayout;
    auto* picture = new QLabel;
    picture->setPixmap(theme::icon(Icon::Film, QColor(0x8c, 0x7a, 0xff)).pixmap(20, 20));
    title->addWidget(picture);
    title->addWidget(label("Clip", "heading"), 1);
    clip->addLayout(title);
    clipName_ = new QLabel;
    clipName_->setWordWrap(true);
    clipDetails_ = label("", "quiet");
    clip->addWidget(clipName_);
    clip->addWidget(clipDetails_);
    clip->addWidget(panel("line"));
    clip->addWidget(new QLabel("If the shape is different"));
    auto* segments = panel("segments");
    auto* two = new QHBoxLayout(segments);
    two->setContentsMargins(3, 3, 3, 3);
    two->setSpacing(2);
    auto* group = new QButtonGroup(this);
    const auto segment = [&](const QString& text, storylab::Fit fit) {
        auto* result = new QPushButton(text);
        result->setObjectName("segment");
        result->setCheckable(true);
        result->setFocusPolicy(Qt::TabFocus);
        group->addButton(result);
        two->addWidget(result, 1);
        connect(result, &QPushButton::clicked, this, [this, fit] {
            edit_.setFit(timeline_->chosen(), fit);
            changed();
        });
        return result;
    };
    showAll_ = segment("Show all", storylab::Fit::ShowAll);
    fill_ = segment("Fill", storylab::Fit::Fill);
    clip->addWidget(segments);
    auto* about = label("Show all adds a soft blurred background. Fill cuts off the sides.", "quiet");
    about->setWordWrap(true);
    clip->addWidget(about);

    emptyBox_ = new QWidget;
    auto* empty = new QVBoxLayout(emptyBox_);
    empty->setContentsMargins(0, 60, 0, 0);
    auto* film = new QLabel;
    film->setPixmap(theme::icon(Icon::Film, QColor(0x50, 0x53, 0x5c)).pixmap(34, 34));
    film->setAlignment(Qt::AlignCenter);
    auto* hint = label("Click a clip to change it", "quiet");
    hint->setAlignment(Qt::AlignCenter);
    empty->addWidget(film);
    empty->addSpacing(8);
    empty->addWidget(hint);

    progress_ = new QProgressBar;
    progress_->setTextVisible(false);
    progress_->setRange(0, 100);
    cancel_ = new QPushButton("Cancel export");
    cancel_->setFocusPolicy(Qt::TabFocus);
    connect(cancel_, &QPushButton::clicked, this, [this] {
        exporter_->cancel();
        cancel_->setEnabled(false);
        say("Stopping...");
    });
    message_ = label("", "quiet");
    message_->setWordWrap(true);

    column->addWidget(clipBox_);
    column->addWidget(emptyBox_);
    column->addStretch(1);
    column->addWidget(message_);
    column->addWidget(progress_);
    column->addWidget(cancel_);
    column->addWidget(label("Your originals are never changed.", "quiet"));
    return box;
}

QWidget* ProjectPage::buildTimeline() {
    auto* box = panel("timeline");
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(0, 6, 0, 4);
    column->setSpacing(0);
    auto* row = new QHBoxLayout;
    row->setContentsMargins(10, 0, 14, 0);
    row->setSpacing(2);
    undo_ = button("action", Icon::Undo, {}, "Undo");
    redo_ = button("action", Icon::Redo, {}, "Redo");
    split_ = button("action", Icon::Split, " Split", "Split the clip at the white line (S)");
    delete_ = button("action", Icon::Trash, " Delete", "Delete the chosen clip");
    connect(undo_, &QPushButton::clicked, this, &ProjectPage::undo);
    connect(redo_, &QPushButton::clicked, this, &ProjectPage::redo);
    connect(split_, &QPushButton::clicked, this, &ProjectPage::split);
    connect(delete_, &QPushButton::clicked, this, &ProjectPage::removeClip);
    for (QPushButton* one : {undo_, redo_, split_, delete_}) row->addWidget(one);
    row->addStretch(1);
    row->addWidget(label("Zoom", "quiet"));
    row->addSpacing(10);
    auto* zoom = new QSlider(Qt::Horizontal);
    zoom->setRange(6, 200);
    zoom->setValue(62);
    zoom->setFixedWidth(110);
    zoom->setFocusPolicy(Qt::TabFocus);
    zoom->setAccessibleName("Zoom the timeline");
    row->addWidget(zoom);
    column->addLayout(row);
    timeline_ = new ClipTimeline;
    column->addWidget(timeline_);
    connect(zoom, &QSlider::valueChanged, timeline_, [this](int value) { timeline_->setZoom(value); });
    return box;
}

std::optional<storylab::Clip> ProjectPage::resolve(const ProjectClip& clip) const {
    const Reel* const reel = library_->find(clip.reel);
    if (!reel || !QFile::exists(reel->file())) return {};
    // The clean copy is used as soon as there is one. It is shorter.
    const double end = std::min(clip.end, reel->length());
    if (end - clip.start < 1.0 / storylab::kExportRate) return {};
    return storylab::Clip{reel->file().toStdString(), clip.start, end, clip.fit};
}

void ProjectPage::open(const QString& id) {
    const Project* const project = projects_->find(id);
    if (!project) return;
    id_ = id;
    edit_ = Edit(project->clips);
    name_->setText(project->name);
    timeline_->choose(-1);
    if (!exporter_->isBusy()) say("");
    refreshReels();
    changed(0);
}

void ProjectPage::leave() {
    if (id_.isEmpty()) return;
    stage_->close();
    const Project* const project = projects_->find(id_);
    const QString id = id_;
    id_.clear();
    // Opening a new project and going back should not leave an empty one behind.
    if (project && project->clips.isEmpty() && project->name.startsWith("My video")) projects_->remove(id);
}

void ProjectPage::refreshReels() {
    list_->clear();
    for (const Reel& reel : library_->reels()) {
        auto* item = new QListWidgetItem(list_);
        const QString id = reel.id;
        auto* row = new ReelRow(reel, library_->thumbnail(reel.id), [this, id] { addReel(id); });
        item->setSizeHint({200, 76});
        list_->setItemWidget(item, row);
        timeline_->setReel(reel.id, reel.name(), reel.length());
    }
}

void ProjectPage::loadPictures(const QString& id) {
    const Reel* const reel = library_->find(id);
    if (!reel || pictured_.value(id) == reel->file()) return;
    pictured_[id] = reel->file();
    QPointer<ProjectPage> self(this);
    QThreadPool::globalInstance()->start([self, id, file = reel->file()] {
        const QVector<QImage> images = pictures::strip(file, ClipTimeline::kPicturesPerSecond, ClipTimeline::kClipHeight * 2);
        QMetaObject::invokeMethod(qApp, [self, id, file, images] {
            if (self && self->pictured_.value(id) == file) self->timeline_->setPictures(id, images);
        }, Qt::QueuedConnection);
    });
}

void ProjectPage::changed(std::optional<double> position) {
    const double at = position.value_or(stage_->position());
    saved_->setText(projects_->setClips(id_, edit_.clips()) ? "Auto saved" : "Could not save. Is the disk full?");
    timeline_->setClips(edit_.clips());
    QVector<storylab::Clip> clips;
    for (const ProjectClip& clip : edit_.clips()) {
        loadPictures(clip.reel);
        // A missing clip keeps its place, so that everything else stays where it is.
        clips.append(resolve(clip).value_or(storylab::Clip{{}, clip.start, clip.end, clip.fit}));
    }
    stage_->setClips(clips);
    stage_->seek(at);
    timeline_->setPosition(stage_->position());
    refreshPanel();
    showTime();
}

void ProjectPage::showTime() { time_->setText(theme::timeText(stage_->position()) + " / " + theme::timeText(edit_.length())); }

void ProjectPage::refreshPanel() {
    const int index = timeline_->chosen();
    const bool chosen = index >= 0 && index < edit_.clips().size(), busy = exporter_->isBusy();
    clipBox_->setVisible(chosen);
    emptyBox_->setVisible(!chosen);
    progress_->setVisible(busy);
    cancel_->setVisible(busy);
    if (!busy) cancel_->setEnabled(true);
    undo_->setEnabled(edit_.canUndo());
    redo_->setEnabled(edit_.canRedo());
    split_->setEnabled(!edit_.clips().isEmpty());
    delete_->setEnabled(chosen);
    export_->setEnabled(!edit_.clips().isEmpty() && !busy);
    if (!chosen) return;
    const ProjectClip& clip = edit_.clips()[index];
    const Reel* const reel = library_->find(clip.reel);
    clipName_->setText(reel ? reel->name() : "This reel is missing");
    clipDetails_->setText(QString("Length:  %1 s\nFrom %2 to %3 in the reel").arg(clip.length(), 0, 'f', 1).arg(theme::timeText(clip.start), theme::timeText(clip.end)));
    (clip.fit == storylab::Fit::Fill ? fill_ : showAll_)->setChecked(true);
}

void ProjectPage::addReel(const QString& id, int index) {
    const Reel* const reel = library_->find(id);
    if (!reel || id_.isEmpty()) return;
    const int place = index < 0 ? int(edit_.clips().size()) : index;
    edit_.insert(place, {id, 0, reel->length(), storylab::Fit::ShowAll});
    timeline_->choose(-1);
    changed(edit_.startOf(place));
}

void ProjectPage::split() {
    const double at = stage_->position();
    stage_->pause();
    if (!edit_.split(at)) {
        if (!edit_.clips().isEmpty()) say("Move the white line to where you want to split.");
        return;
    }
    say("");
    // Choose the part after the cut, which is where the line is.
    timeline_->setClips(edit_.clips());
    timeline_->choose(edit_.at(at + 0.001));
    changed(at);
}

void ProjectPage::removeClip() {
    const int index = timeline_->chosen();
    if (index < 0) return;
    const double start = edit_.startOf(index);
    edit_.remove(index);
    timeline_->choose(-1);
    changed(start);
}

void ProjectPage::undo() {
    edit_.undo();
    timeline_->choose(-1);
    changed();
}

void ProjectPage::redo() {
    edit_.redo();
    timeline_->choose(-1);
    changed();
}

void ProjectPage::chooseExport() {
    const Project* const project = projects_->find(id_);
    if (!project || edit_.clips().isEmpty() || exporter_->isBusy()) return;
    stage_->pause();
    QString name = project->name;
    name.replace('/', '-').replace(':', '-');
    const QString base = library_->choices().downloadFolder + "/" + name;
    QString file = base + ".mp4";
    for (int n = 2; QFile::exists(file); ++n) file = QString("%1 %2.mp4").arg(base).arg(n);
    file = QFileDialog::getSaveFileName(this, "Export the video", file, "Video (*.mp4)");
    if (file.isEmpty()) return;
    if (QFileInfo(file).suffix().toLower() != "mp4") file += ".mp4";
    Choices choices = library_->choices();
    choices.downloadFolder = QFileInfo(file).absolutePath();
    library_->setChoices(choices);
    exportTo(file);
}

void ProjectPage::exportTo(const QString& file) {
    std::vector<storylab::Clip> clips;
    for (const ProjectClip& clip : edit_.clips()) {
        const auto one = resolve(clip);
        if (!one) {
            say("One of the clips is missing its reel. Delete that clip, or add the reel again.", "problem");
            return;
        }
        clips.push_back(*one);
    }
    if (library_->owns(file)) {
        say("That is one of your reels. Please choose another name, so it stays safe.", "problem");
        return;
    }
    // The person already agreed in the dialog if this replaces a file.
    if (QFile::exists(file) && !QFile::remove(file)) {
        say("Could not replace that file.", "problem");
        return;
    }
    progress_->setValue(0);
    exporting_.start();
    exporter_->start(clips, file);
    say("Exporting...");
    refreshPanel();
}

void ProjectPage::say(const QString& text, const char* kind) {
    message_->setText(text);
    if (message_->objectName() == kind) return;
    message_->setObjectName(kind);
    message_->style()->unpolish(message_);
    message_->style()->polish(message_);
}
