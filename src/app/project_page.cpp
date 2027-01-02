#include "app/project_page.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QDir>
#include <QDrag>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QStyle>
#include <QStandardPaths>
#include <QThreadPool>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <memory>

#include "app/clip_timeline.h"
#include "app/dial.h"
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

QString percent(int value) { return QString("%1%").arg(value); }
QString tenths(int value) { return QString("%1 s").arg(value / 10.0, 0, 'f', 1); }
QString plainNumber(int value) { return QString::number(value); }

const QColor kColours[] = {QColor(0xff, 0xff, 0xff), QColor(0x14, 0x14, 0x14), QColor(0xff, 0xe1, 0x4d), QColor(0xff, 0x5c, 0x7a), QColor(0x4c, 0xc3, 0xff)};

// A ready-made style, shown as it will look.
class StyleCard : public QPushButton {
public:
    explicit StyleCard(const TextStyle& style) : name_(style.name) {
        setFixedHeight(66);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setAccessibleName("Add a text: " + name_);
        TextItem text = style.text;
        text.words.replace('\n', ' ');
        if (text.words.size() > 18) text.words = text.words.left(16) + "...";
        picture_ = text_art::draw(text, nullptr);
        small_ = style.text.size < 50;
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        p.setPen(hasFocus() ? QPen(theme::kAccent, 1.5) : QPen(Qt::NoPen));
        p.setBrush(underMouse() ? QColor(0x36, 0x39, 0x41) : theme::kRaised);
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 8, 8);
        const QSizeF size = QSizeF(picture_.size()).scaled(width() - 44, small_ ? 17 : 29, Qt::KeepAspectRatio);
        p.drawImage(QRectF(QPointF((width() - size.width()) / 2, (height() - 10 - size.height()) / 2), size), picture_);
        QFont small = font();
        small.setPixelSize(10);
        p.setFont(small);
        p.setPen(theme::kQuiet);
        p.drawText(QRect(10, height() - 18, width() - 20, 14), Qt::AlignVCenter, name_);
    }

private:
    QString name_;
    QImage picture_;
    bool small_ = false;
};

QWidget* line() { return panel("line"); }

QHBoxLayout* heading(Icon icon, const QString& text) {
    auto* row = new QHBoxLayout;
    auto* picture = new QLabel;
    picture->setPixmap(theme::icon(icon, QColor(0x8c, 0x7a, 0xff)).pixmap(20, 20));
    row->addWidget(picture);
    row->addWidget(label(text, "heading"), 1);
    return row;
}

QLabel* hint(const QString& text) {
    auto* result = label(text, "quiet");
    result->setWordWrap(true);
    return result;
}

QCheckBox* check(const QString& text) {
    auto* box = new QCheckBox(text);
    box->setFocusPolicy(Qt::TabFocus);
    return box;
}

// A column for one kind of thing in the panel.
QVBoxLayout* boxColumn(QWidget* box) {
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(12);
    return column;
}

// Makes a widget scroll when there is not enough room for it.
QScrollArea* scrolling(QWidget* content) {
    content->setObjectName("scrolled");
    auto* scroll = new QScrollArea;
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setAutoFillBackground(false);
    scroll->setFocusPolicy(Qt::NoFocus);
    return scroll;
}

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
    middle->addWidget(buildSources());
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
    connect(timeline_, &ClipTimeline::chose, this, [this] {
        typing_ = false;
        stage_->chooseText(timeline_->chosenText());
        refreshPanel();
    });
    connect(timeline_, &ClipTimeline::textPlaced, this, [this](int index, double at, double length) {
        adjust([=](Content& content) {
            content.texts[index].at = at;
            content.texts[index].length = length;
        });
    });
    connect(timeline_, &ClipTimeline::musicPlaced, this, [this](int index, double at, double length, bool fromStart) {
        const double whole = songs_.value(edit_.music()[index].file).length;
        adjust([=](Content& content) {
            ProjectMusic& music = content.music[index];
            if (fromStart) {
                // It begins later in the song as well, so that the rest stays in step.
                const double start = std::max(0.0, music.end - length);
                music.at += start - music.start;
                music.start = start;
            } else if (at == music.at) {
                music.end = std::min(music.start + length, whole > 0 ? whole : music.end);
            } else {
                music.at = at;
            }
        });
    });
    connect(stage_, &Stage::textChosen, this, [this](int index) {
        typing_ = false;
        timeline_->chooseText(index);
        refreshPanel();
    });
    connect(stage_, &Stage::textEditWanted, this, [this] {
        words_->setFocus();
        words_->selectAll();
    });
    connect(stage_, &Stage::textGrabbed, this, [this] { edit_.begin(); });
    connect(stage_, &Stage::textMoved, this, [this](int index, double x, double y) {
        adjust([=](Content& content) {
            content.texts[index].x = x;
            content.texts[index].y = y;
        });
    });
    connect(stage_, &Stage::textSized, this, [this](int index, int size) { adjust([=](Content& content) { content.texts[index].size = size; }); });
    connect(stage_, &Stage::textReleased, this, [this] { changed(); });
    connect(timeline_, &ClipTimeline::cutPressed, this, &ProjectPage::split);
    connect(timeline_, &ClipTimeline::reelDropped, this, &ProjectPage::addReel);
    connect(timeline_, &ClipTimeline::moved, this, [this](int from, int to) {
        edit_.move(from, to);
        timeline_->choose(to);
        changed(edit_.startOf(to));
    });
    connect(timeline_, &ClipTimeline::trimStarted, this, [this] {
        stage_->pause();
        edit_.begin();
    });
    connect(timeline_, &ClipTimeline::trimmed, this, [this](int index, double start, double end) {
        const ProjectClip before = edit_.clips()[index];
        const Reel* const reel = library_->find(before.reel);
        edit_.trim(index, start, end, reel ? reel->length() : before.end);
        const ProjectClip& now = edit_.clips()[index];
        timeline_->setContent(edit_.content());
        // Show the picture at the end that moves, because that is what matters.
        if (const auto clip = resolve(now)) {
            stage_->peek(*clip, now.start != before.start ? now.start : std::max(now.start, now.end - 1.0 / storylab::kExportRate));
        }
        refreshPanel();
    });
    connect(timeline_, &ClipTimeline::trimEnded, this, [this] {
        const int index = timeline_->chosen();
        if (index < 0) {  // a text or music
            changed();
            return;
        }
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
    key(Qt::Key_Delete, [this] { removeChosen(); });
    key(Qt::Key_Backspace, [this] { removeChosen(); });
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

// What can be put into the video: reels, texts and music, each behind a tab.
QWidget* ProjectPage::buildSources() {
    auto* box = panel();
    box->setFixedWidth(250);
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(8, 8, 8, 8);
    column->setSpacing(8);
    auto* tabs = new QHBoxLayout;
    tabs->setSpacing(4);
    sources_ = new QStackedWidget;
    sources_->setObjectName("sources");
    auto* group = new QButtonGroup(this);
    const auto add = [&](Icon icon, const QString& name, QWidget* page) {
        auto* tab = new QToolButton;
        tab->setObjectName("source");
        tab->setIcon(theme::icon(icon));
        tab->setIconSize({20, 20});
        tab->setText(name);
        tab->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        tab->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        tab->setCheckable(true);
        tab->setFocusPolicy(Qt::TabFocus);
        group->addButton(tab, sources_->addWidget(page));
        tabs->addWidget(tab, 1);
        return tab;
    };

    auto* reels = new QWidget;
    auto* reelColumn = new QVBoxLayout(reels);
    reelColumn->setContentsMargins(2, 0, 2, 0);
    auto* top = new QHBoxLayout;
    top->addWidget(hint("Drag a reel onto the timeline, or press + on it."), 1);
    auto* more = button("tool", Icon::Plus, {}, "Add reels", 20);
    connect(more, &QPushButton::clicked, this, &ProjectPage::chooseReels);
    top->addWidget(more);
    reelColumn->addLayout(top);
    list_ = new QListWidget;
    list_->setSelectionMode(QAbstractItemView::NoSelection);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list_->setFocusPolicy(Qt::NoFocus);
    reelColumn->addWidget(list_, 1);

    add(Icon::Film, "Reels", reels)->setChecked(true);
    add(Icon::Text, "Text", scrolling(buildTexts()));
    add(Icon::Music, "Music", scrolling(buildSongs()));
    connect(group, &QButtonGroup::idClicked, sources_, &QStackedWidget::setCurrentIndex);
    column->addLayout(tabs);
    column->addWidget(sources_, 1);
    return box;
}

QWidget* ProjectPage::buildTexts() {
    auto* content = new QWidget;
    auto* column = new QVBoxLayout(content);
    column->setContentsMargins(2, 0, 2, 0);
    column->addWidget(hint("Click one to add it at the white line."));
    for (const TextStyle& style : text_art::styles()) {
        auto* card = new StyleCard(style);
        connect(card, &QPushButton::clicked, this, [this, text = style.text] { addText(text); });
        column->addWidget(card);
    }
    column->addStretch();
    return content;
}

QWidget* ProjectPage::buildSongs() {
    auto* content = new QWidget;
    auto* column = new QVBoxLayout(content);
    column->setContentsMargins(2, 0, 2, 0);
    auto* add = new QPushButton(theme::icon(Icon::Plus), " Add music");
    add->setFocusPolicy(Qt::TabFocus);
    connect(add, &QPushButton::clicked, this, [this] {
        addSongs(QFileDialog::getOpenFileNames(this, "Choose music", QStandardPaths::writableLocation(QStandardPaths::MusicLocation),
                                               "Music (*.mp3 *.m4a *.wav *.aac *.flac *.ogg *.aif *.aiff)"));
    });
    column->addWidget(add);
    songRows_ = new QVBoxLayout;
    songRows_->setSpacing(2);
    column->addLayout(songRows_);
    column->addWidget(hint("StoryLab has no songs of its own. Use music that you are allowed to use."));
    column->addStretch();
    return content;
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

// Shows what is chosen, and what can be changed about it.
QWidget* ProjectPage::buildPanel() {
    auto* box = panel();
    box->setFixedWidth(270);
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(4, 4, 4, 14);
    column->setSpacing(10);

    auto* content = new QWidget;
    auto* inside = new QVBoxLayout(content);
    inside->setContentsMargins(14, 14, 14, 4);
    clipBox_ = buildClipPanel();
    textBox_ = buildTextPanel();
    musicBox_ = buildMusicPanel();
    emptyBox_ = new QWidget;
    auto* empty = new QVBoxLayout(emptyBox_);
    empty->setContentsMargins(0, 60, 0, 0);
    auto* film = new QLabel;
    film->setPixmap(theme::icon(Icon::Film, QColor(0x50, 0x53, 0x5c)).pixmap(34, 34));
    film->setAlignment(Qt::AlignCenter);
    auto* words = hint("Click a clip, a text or music to change it");
    words->setAlignment(Qt::AlignCenter);
    empty->addWidget(film);
    empty->addSpacing(8);
    empty->addWidget(words);
    for (QWidget* one : {clipBox_, textBox_, musicBox_, emptyBox_}) inside->addWidget(one);
    inside->addStretch(1);
    column->addWidget(scrolling(content), 1);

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
    message_ = hint("");
    auto* below = new QVBoxLayout;
    below->setContentsMargins(14, 0, 14, 0);
    below->addWidget(message_);
    below->addWidget(progress_);
    below->addWidget(cancel_);
    below->addWidget(label("Your originals are never changed.", "quiet"));
    column->addLayout(below);
    return box;
}

void ProjectPage::tie(Dial* dial, const std::function<void(Content&, int)>& how) {
    connect(dial, &Dial::began, this, [this] { edit_.begin(); });
    connect(dial, &Dial::moved, this, [this, how](int value) { adjust([&](Content& content) { how(content, value); }); });
    connect(dial, &Dial::ended, this, [this] { changed(); });
}

QWidget* ProjectPage::buildClipPanel() {
    auto* box = new QWidget;
    auto* column = boxColumn(box);
    column->addLayout(heading(Icon::Film, "Clip"));
    clipName_ = new QLabel;
    clipName_->setWordWrap(true);
    clipDetails_ = label("", "quiet");
    column->addWidget(clipName_);
    column->addWidget(clipDetails_);
    column->addWidget(line());
    sound_ = check("Sound");
    connect(sound_, &QCheckBox::clicked, this, [this](bool on) {
        edit_.change([&](Content& content) { content.clips[timeline_->chosen()].muted = !on; });
        changed();
    });
    clipVolume_ = new Dial("Volume", 0, 100, percent);
    clipIn_ = new Dial("Fade in", 0, 30, tenths);
    clipOut_ = new Dial("Fade out", 0, 30, tenths);
    tie(clipVolume_, [this](Content& content, int value) { content.clips[timeline_->chosen()].volume = value / 100.0; });
    tie(clipIn_, [this](Content& content, int value) { content.clips[timeline_->chosen()].fadeIn = value / 10.0; });
    tie(clipOut_, [this](Content& content, int value) { content.clips[timeline_->chosen()].fadeOut = value / 10.0; });
    column->addWidget(sound_);
    for (Dial* dial : {clipVolume_, clipIn_, clipOut_}) column->addWidget(dial);
    column->addWidget(line());
    column->addWidget(new QLabel("If the shape is different"));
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
    column->addWidget(segments);
    column->addWidget(hint("Show all adds a soft blurred background. Fill cuts off the sides."));
    return box;
}

void ProjectPage::changeText(const std::function<void(TextItem&)>& how) {
    const int index = timeline_->chosenText();
    if (index < 0) return;
    edit_.change([&](Content& content) { how(content.texts[index]); });
    changed();
}

QWidget* ProjectPage::buildTextPanel() {
    auto* box = new QWidget;
    auto* column = boxColumn(box);
    column->addLayout(heading(Icon::Text, "Text"));
    words_ = new QPlainTextEdit;
    words_->setObjectName("words");
    words_->setFixedHeight(62);
    words_->setTabChangesFocus(true);
    words_->setAccessibleName("The words");
    words_->installEventFilter(this);
    connect(words_, &QPlainTextEdit::textChanged, this, [this] {
        const int index = timeline_->chosenText();
        if (index < 0) return;
        if (!typing_) edit_.begin();
        typing_ = true;
        adjust([&](Content& content) { content.texts[index].words = words_->toPlainText(); });
        changed();
    });
    column->addWidget(words_);

    font_ = new QFontComboBox;
    font_->setEditable(false);
    font_->setFocusPolicy(Qt::TabFocus);
    font_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    font_->setAccessibleName("Font");
    connect(font_, &QComboBox::textActivated, this, [this](const QString& name) { changeText([&](TextItem& text) { text.font = name; }); });
    const auto letter = [this](const QString& name, const QString& tip, bool TextItem::* what) {
        auto* result = new QPushButton(name);
        result->setObjectName("letter");
        result->setCheckable(true);
        result->setFixedSize(34, 34);
        result->setFocusPolicy(Qt::TabFocus);
        result->setToolTip(tip);
        result->setAccessibleName(tip);
        connect(result, &QPushButton::clicked, this, [this, what](bool on) { changeText([&](TextItem& text) { text.*what = on; }); });
        return result;
    };
    words_->setMinimumWidth(0);
    bold_ = letter("B", "Bold", &TextItem::bold);
    italic_ = letter("I", "Italic", &TextItem::italic);
    auto* fonts = new QHBoxLayout;
    fonts->setSpacing(6);
    fonts->addWidget(font_, 1);
    fonts->addWidget(bold_);
    fonts->addWidget(italic_);
    column->addLayout(fonts);

    size_ = new Dial("Size", 20, 400, plainNumber);
    tie(size_, [this](Content& content, int value) { content.texts[timeline_->chosenText()].size = value; });
    column->addWidget(size_);
    auto* row = new QHBoxLayout;
    row->setSpacing(5);
    auto* colour = label("Colour", "quiet");
    colour->setFixedWidth(62);
    row->addWidget(colour);
    for (int i = 0; i < 6; ++i) {
        auto* swatch = new QPushButton;
        swatch->setFixedSize(21, 21);
        swatch->setCheckable(true);
        swatch->setFocusPolicy(Qt::TabFocus);
        const QString fill = i < 5 ? kColours[i].name() : QString("qconicalgradient(cx:0.5, cy:0.5, angle:0, stop:0 #ff4d4d, stop:0.17 #ffe14d, stop:0.33 #4dff88, stop:0.5 #4de1ff, stop:0.67 #4d6bff, stop:0.83 #ff4df0, stop:1 #ff4d4d)");
        swatch->setStyleSheet(QString("QPushButton { background: %1; border: 1px solid #55585f; border-radius: 10px; padding: 0; } QPushButton:checked { border: 3px solid %2; }").arg(fill, theme::kAccent.name()));
        swatch->setAccessibleName(i < 5 ? "Colour " + kColours[i].name() : QString("Another colour"));
        swatch->setToolTip(i < 5 ? QString() : QString("Another colour"));
        connect(swatch, &QPushButton::clicked, this, [this, i] {
            const int index = timeline_->chosenText();
            if (index < 0) return;
            const QColor chosen = i < 5 ? kColours[i] : QColorDialog::getColor(edit_.texts()[index].colour, this, "Colour of the text");
            if (chosen.isValid()) changeText([&](TextItem& text) { text.colour = chosen; });
            refreshPanel();
        });
        colours_ << swatch;
        row->addWidget(swatch);
    }
    row->addStretch();
    column->addLayout(row);
    outline_ = new Dial("Outline", 0, 30, plainNumber);
    tie(outline_, [this](Content& content, int value) { content.texts[timeline_->chosenText()].outline = value; });
    column->addWidget(outline_);
    back_ = check("A box behind it");
    connect(back_, &QCheckBox::clicked, this, [this](bool on) {
        // One that the words can be read on.
        changeText([&](TextItem& text) { text.back = !on ? QColor() : text.colour.lightness() > 110 ? QColor(0x14, 0x14, 0x14) : QColor(0xff, 0xe1, 0x4d); });
    });
    column->addWidget(back_);
    column->addWidget(line());
    textIn_ = new Dial("Fade in", 0, 20, tenths);
    textOut_ = new Dial("Fade out", 0, 20, tenths);
    tie(textIn_, [this](Content& content, int value) { content.texts[timeline_->chosenText()].fadeIn = value / 10.0; });
    tie(textOut_, [this](Content& content, int value) { content.texts[timeline_->chosenText()].fadeOut = value / 10.0; });
    column->addWidget(textIn_);
    column->addWidget(textOut_);
    column->addWidget(hint("Drag it on the video to place it. Drag its ends on the timeline to say when."));
    return box;
}

QWidget* ProjectPage::buildMusicPanel() {
    auto* box = new QWidget;
    auto* column = boxColumn(box);
    column->addLayout(heading(Icon::Music, "Music"));
    songName_ = new QLabel;
    songName_->setWordWrap(true);
    songDetails_ = label("", "quiet");
    column->addWidget(songName_);
    column->addWidget(songDetails_);
    songVolume_ = new Dial("Volume", 0, 100, percent);
    songIn_ = new Dial("Fade in", 0, 50, tenths);
    songOut_ = new Dial("Fade out", 0, 50, tenths);
    tie(songVolume_, [this](Content& content, int value) { content.music[timeline_->chosenMusic()].volume = value / 100.0; });
    tie(songIn_, [this](Content& content, int value) { content.music[timeline_->chosenMusic()].fadeIn = value / 10.0; });
    tie(songOut_, [this](Content& content, int value) { content.music[timeline_->chosenMusic()].fadeOut = value / 10.0; });
    for (Dial* dial : {songVolume_, songIn_, songOut_}) column->addWidget(dial);
    column->addWidget(line());
    column->addWidget(new QLabel("Sound of the reels"));
    reelsVolume_ = new Dial("Volume", 0, 100, percent);
    tie(reelsVolume_, [](Content& content, int value) { content.reelsVolume = value / 100.0; });
    column->addWidget(reelsVolume_);
    column->addWidget(hint("Makes all reels quieter at once, so the music comes through."));
    column->addWidget(line());
    snap_ = check("Snap cuts to the beat");
    snap_->setChecked(library_->choices().snapToBeat);
    connect(snap_, &QCheckBox::toggled, this, [this](bool on) {
        Choices choices = library_->choices();
        choices.snapToBeat = on;
        library_->setChoices(choices);
        timeline_->setSnapping(on);
        timeline_->update();
    });
    column->addWidget(snap_);
    column->addWidget(hint("When you trim a clip, its end jumps to a beat of the music. The yellow dots show them."));
    return box;
}

// Leaving the words ends the step, so the next letters are a new one.
bool ProjectPage::eventFilter(QObject* object, QEvent* event) {
    if (object == words_ && event->type() == QEvent::FocusOut) typing_ = false;
    return QWidget::eventFilter(object, event);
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
    delete_ = button("action", Icon::Trash, " Delete", "Delete what is chosen");
    connect(undo_, &QPushButton::clicked, this, &ProjectPage::undo);
    connect(redo_, &QPushButton::clicked, this, &ProjectPage::redo);
    connect(split_, &QPushButton::clicked, this, &ProjectPage::split);
    connect(delete_, &QPushButton::clicked, this, &ProjectPage::removeChosen);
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
    timeline_->setSnapping(library_->choices().snapToBeat);
    connect(zoom, &QSlider::valueChanged, timeline_, [this](int value) { timeline_->setZoom(value); });
    return box;
}

std::optional<storylab::Clip> ProjectPage::resolve(const ProjectClip& clip) const {
    const Reel* const reel = library_->find(clip.reel);
    if (!reel || !QFile::exists(reel->file())) return {};
    // The clean copy is used as soon as there is one. It is shorter.
    const double end = std::min(clip.end, reel->length());
    if (end - clip.start < 1.0 / storylab::kExportRate) return {};
    return storylab::Clip{reel->file().toStdString(), clip.start, end, clip.fit, clip.loudness() * edit_.content().reelsVolume, clip.fadeIn, clip.fadeOut};
}

void ProjectPage::open(const QString& id) {
    const Project* const project = projects_->find(id);
    if (!project) return;
    id_ = id;
    edit_ = Edit(project->content);
    typing_ = false;
    name_->setText(project->name);
    timeline_->choose(-1);
    stage_->chooseText(-1);
    if (!exporter_->isBusy()) say("");
    refreshReels();
    refreshSongs();
    changed(0);
}

void ProjectPage::leave() {
    if (id_.isEmpty()) return;
    stage_->close();
    stage_->setTexts({});
    stage_->setMusic({});
    const Project* const project = projects_->find(id_);
    const QString id = id_;
    id_.clear();
    // Opening a new project and going back should not leave an empty one behind.
    if (project && project->content.isEmpty() && project->name.startsWith("My video")) projects_->remove(id);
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
        const Sound sound = sounds::read(file);
        QMetaObject::invokeMethod(qApp, [self, id, file, sound] {
            if (self && self->pictured_.value(id) == file) self->timeline_->setSound(id, sound);
        }, Qt::QueuedConnection);
    });
}

void ProjectPage::loadSong(const QString& file) {
    if (songs_.contains(file) || reading_.contains(file)) return;
    reading_ << file;
    QPointer<ProjectPage> self(this);
    QThreadPool::globalInstance()->start([self, file] {
        const Sound sound = sounds::read(file);
        QMetaObject::invokeMethod(qApp, [self, file, sound] {
            if (!self) return;
            self->reading_.remove(file);
            self->songs_[file] = sound;
            self->timeline_->setSong(file, QFileInfo(file).fileName(), sound);
            self->refreshSongs();
        }, Qt::QueuedConnection);
    });
}

void ProjectPage::changed(std::optional<double> position) {
    saved_->setText(projects_->setContent(id_, edit_.content()) ? "Auto saved" : "Could not save. Is the disk full?");
    showContent();
    if (position) stage_->seek(*position);
    timeline_->setPosition(stage_->position());
    refreshPanel();
    showTime();
}

void ProjectPage::adjust(const std::function<void(Content&)>& how) {
    edit_.adjust(how);
    showContent();
    refreshPanel();
}

void ProjectPage::showContent() {
    timeline_->setContent(edit_.content());
    QVector<storylab::Clip> clips;
    for (const ProjectClip& clip : edit_.clips()) {
        loadPictures(clip.reel);
        // A missing clip keeps its place, so that everything else stays where it is.
        clips.append(resolve(clip).value_or(storylab::Clip{{}, clip.start, clip.end, clip.fit}));
    }
    stage_->setClips(clips);
    stage_->setTexts(edit_.texts());
    QVector<storylab::Music> music;
    for (const ProjectMusic& one : edit_.music()) {
        loadSong(one.file);
        music.append({one.file.toStdString(), one.start, one.end, one.at, one.volume, one.fadeIn, one.fadeOut});
    }
    stage_->setMusic(music);
}

void ProjectPage::showTime() { time_->setText(theme::timeText(stage_->position()) + " / " + theme::timeText(edit_.length())); }

void ProjectPage::refreshPanel() {
    const int clip = timeline_->chosen(), text = timeline_->chosenText(), music = timeline_->chosenMusic();
    const bool busy = exporter_->isBusy();
    clipBox_->setVisible(clip >= 0);
    textBox_->setVisible(text >= 0);
    musicBox_->setVisible(music >= 0);
    emptyBox_->setVisible(clip < 0 && text < 0 && music < 0);
    progress_->setVisible(busy);
    cancel_->setVisible(busy);
    if (!busy) cancel_->setEnabled(true);
    undo_->setEnabled(edit_.canUndo());
    redo_->setEnabled(edit_.canRedo());
    split_->setEnabled(!edit_.clips().isEmpty());
    delete_->setEnabled(clip >= 0 || text >= 0 || music >= 0);
    export_->setEnabled(!edit_.clips().isEmpty() && !busy);
    const auto tenthsOf = [](double seconds) { return int(std::lround(seconds * 10)); };
    const auto percentOf = [](double value) { return int(std::lround(value * 100)); };
    if (clip >= 0) {
        const ProjectClip& one = edit_.clips()[clip];
        const Reel* const reel = library_->find(one.reel);
        clipName_->setText(reel ? reel->name() : "This reel is missing");
        clipDetails_->setText(QString("Length:  %1 s\nFrom %2 to %3 in the reel").arg(one.length(), 0, 'f', 1).arg(theme::timeText(one.start), theme::timeText(one.end)));
        (one.fit == storylab::Fit::Fill ? fill_ : showAll_)->setChecked(true);
        sound_->setChecked(!one.muted);
        clipVolume_->setValue(percentOf(one.volume));
        clipIn_->setValue(tenthsOf(one.fadeIn));
        clipOut_->setValue(tenthsOf(one.fadeOut));
        for (Dial* dial : {clipVolume_, clipIn_, clipOut_}) dial->setEnabled(!one.muted);
    }
    if (text >= 0) {
        const TextItem& one = edit_.texts()[text];
        if (words_->toPlainText() != one.words) {
            const QSignalBlocker quiet(words_);
            words_->setPlainText(one.words);
        }
        const QSignalBlocker quiet(font_);
        font_->setCurrentFont(one.font.isEmpty() ? QApplication::font() : QFont(one.font));
        bold_->setChecked(one.bold);
        italic_->setChecked(one.italic);
        size_->setValue(one.size);
        outline_->setValue(one.outline);
        back_->setChecked(one.back.isValid());
        textIn_->setValue(tenthsOf(one.fadeIn));
        textOut_->setValue(tenthsOf(one.fadeOut));
        bool known = false;
        for (int i = 0; i < 5; ++i) {
            colours_[i]->setChecked(one.colour == kColours[i]);
            known = known || one.colour == kColours[i];
        }
        colours_[5]->setChecked(!known);
    }
    if (music >= 0) {
        const ProjectMusic& one = edit_.music()[music];
        songName_->setText(QFileInfo(one.file).fileName());
        songDetails_->setText(QFile::exists(one.file) ? QString("From %1 to %2 in the song").arg(theme::timeText(one.start), theme::timeText(one.end))
                                                      : QString("This song was moved or deleted."));
        songVolume_->setValue(percentOf(one.volume));
        songIn_->setValue(tenthsOf(one.fadeIn));
        songOut_->setValue(tenthsOf(one.fadeOut));
        reelsVolume_->setValue(percentOf(edit_.content().reelsVolume));
    }
}

void ProjectPage::refreshSongs() {
    while (QLayoutItem* const row = songRows_->takeAt(0)) {
        if (row->widget()) {
            row->widget()->hide();
            row->widget()->deleteLater();
        }
        delete row;
    }
    for (const QString& file : library_->choices().songs) {
        if (!QFile::exists(file)) continue;
        loadSong(file);
        auto* row = new QWidget;
        auto* inside = new QHBoxLayout(row);
        inside->setContentsMargins(4, 5, 2, 5);
        inside->setSpacing(10);
        auto* picture = new QLabel;
        picture->setFixedSize(42, 42);
        picture->setAlignment(Qt::AlignCenter);
        picture->setPixmap(theme::icon(Icon::Music).pixmap(20, 20));
        picture->setStyleSheet("background: #1d8a6f; border-radius: 7px;");
        auto* words = new QVBoxLayout;
        words->setSpacing(3);
        auto* name = new QLabel;
        name->setText(name->fontMetrics().elidedText(QFileInfo(file).completeBaseName(), Qt::ElideRight, 118));
        const Sound sound = songs_.value(file);
        words->addWidget(name);
        words->addWidget(label(reading_.contains(file) ? "Reading..." : sound.isEmpty() ? "No sound in it" : theme::timeText(sound.length).section('.', 0, 0), "quiet"));
        auto* plus = button("round", Icon::Plus, {}, "Add " + QFileInfo(file).fileName() + " to the video", 16);
        plus->setFixedSize(24, 24);
        plus->setEnabled(!sound.isEmpty());
        connect(plus, &QPushButton::clicked, this, [this, file] { addMusic(file); });
        inside->addWidget(picture);
        inside->addLayout(words, 1);
        inside->addWidget(plus);
        row->setToolTip(QFileInfo(file).fileName());
        songRows_->addWidget(row);
    }
}

void ProjectPage::addSongs(const QStringList& files) {
    Choices choices = library_->choices();
    for (const QString& file : files) {
        const QString path = QFileInfo(file).absoluteFilePath();
        choices.songs.removeAll(path);
        choices.songs.prepend(path);
    }
    library_->setChoices(choices);
    refreshSongs();
}

void ProjectPage::addMusic(const QString& file) {
    if (id_.isEmpty()) return;
    if (!songs_.contains(file)) {
        songs_[file] = sounds::read(file);
        timeline_->setSong(file, QFileInfo(file).fileName(), songs_[file]);
    }
    const double whole = songs_[file].length, video = edit_.length();
    if (whole <= 0) return;
    // After the music that is there already, if the video goes on for longer.
    double at = 0;
    for (const ProjectMusic& one : edit_.music()) at = std::max(at, one.at + one.length());
    if (at >= video - 0.5) at = 0;
    ProjectMusic music;
    music.file = file;
    music.at = at;
    music.end = std::min(whole, video > 0 ? video - at : whole);
    music.fadeIn = 0.5;
    music.fadeOut = std::min(1.5, music.length() / 3);
    edit_.change([&](Content& content) { content.music << music; });
    timeline_->setContent(edit_.content());
    timeline_->chooseMusic(int(edit_.music().size()) - 1);
    stage_->chooseText(-1);
    changed();
    setFocus();
}

void ProjectPage::addText(const TextItem& style) {
    if (id_.isEmpty()) return;
    stage_->pause();
    TextItem text = style;
    // Right at the end there would be nothing to see of it.
    const double video = edit_.length();
    text.at = video > 1 ? std::min(stage_->position(), video - 1) : 0;
    if (video > 1) text.length = std::min(text.length, video - text.at);
    edit_.change([&](Content& content) { content.texts << text; });
    const int index = int(edit_.texts().size()) - 1;
    timeline_->setContent(edit_.content());
    timeline_->chooseText(index);
    typing_ = false;
    changed();
    // A moment later, so that it is seen although it fades in.
    stage_->chooseText(index);
    words_->setFocus();
    words_->selectAll();
}

void ProjectPage::addReel(const QString& id, int index) {
    const Reel* const reel = library_->find(id);
    if (!reel || id_.isEmpty()) return;
    const int place = index < 0 ? int(edit_.clips().size()) : index;
    ProjectClip clip;
    clip.reel = id;
    clip.end = reel->length();
    edit_.insert(place, clip);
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
    timeline_->setContent(edit_.content());
    timeline_->choose(edit_.at(at + 0.001));
    changed(at);
}

void ProjectPage::removeChosen() {
    const int clip = timeline_->chosen(), text = timeline_->chosenText(), music = timeline_->chosenMusic();
    if (clip >= 0) {
        const double start = edit_.startOf(clip);
        edit_.remove(clip);
        timeline_->choose(-1);
        changed(start);
        return;
    }
    if (text < 0 && music < 0) return;
    edit_.change([&](Content& content) {
        if (text >= 0) content.texts.removeAt(text);
        else content.music.removeAt(music);
    });
    timeline_->choose(-1);
    stage_->chooseText(-1);
    changed();
}

void ProjectPage::undo() {
    edit_.undo();
    typing_ = false;
    timeline_->choose(-1);
    stage_->chooseText(-1);
    changed();
}

void ProjectPage::redo() {
    edit_.redo();
    typing_ = false;
    timeline_->choose(-1);
    stage_->chooseText(-1);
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
    storylab::Composition video;
    for (const ProjectClip& clip : edit_.clips()) {
        const auto one = resolve(clip);
        if (!one) {
            say("One of the clips is missing its reel. Delete that clip, or add the reel again.", "problem");
            return;
        }
        video.clips.push_back(*one);
    }
    for (const ProjectMusic& one : edit_.music()) {
        if (!QFile::exists(one.file)) {
            say("The song " + QFileInfo(one.file).fileName() + " was moved or deleted. Delete it from the timeline, or put it back.", "problem");
            return;
        }
        if (QFileInfo(one.file) == QFileInfo(file)) {
            say("That is one of your songs. Please choose another name.", "problem");
            return;
        }
        video.music.push_back({one.file.toStdString(), one.start, one.end, one.at, one.volume, one.fadeIn, one.fadeOut});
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
    // The same pictures of the texts that the preview shows.
    const auto pictures = std::make_shared<QTemporaryDir>();
    for (int i = 0; i < edit_.texts().size(); ++i) {
        const TextItem& text = edit_.texts()[i];
        if (text.words.trimmed().isEmpty()) continue;
        QRectF area;
        const QString picture = pictures->filePath(QString("%1.png").arg(i));
        if (!text_art::draw(text, &area).save(picture)) {
            say("Could not write to the temporary folder. Is the disk full?", "problem");
            return;
        }
        video.overlays.push_back({picture.toStdString(), int(area.x()), int(area.y()), text.at, text.length, text.fadeIn, text.fadeOut});
    }
    exporter_->start(video, file, pictures);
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
