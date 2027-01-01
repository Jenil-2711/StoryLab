#include "app/main_window.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QStackedWidget>
#include <QStandardPaths>

#include "app/editor_page.h"
#include "app/home_page.h"
#include "app/theme.h"
#include "engine/process.h"
#include "engine/video_info.h"

MainWindow::MainWindow(const QString& libraryFolder) : library_(libraryFolder), queue_(&library_) {
    setWindowTitle("StoryLab");
    setMinimumSize(980, 640);
    resize(1280, 820);
    setAcceptDrops(true);

    pages_ = new QStackedWidget;
    home_ = new HomePage(&library_, &queue_);
    editor_ = new EditorPage(&library_, &queue_);
    pages_->addWidget(home_);
    pages_->addWidget(editor_);
    setCentralWidget(pages_);
    goTo(home_);

    connect(home_, &HomePage::chooseReels, this, &MainWindow::chooseReels);
    connect(home_, &HomePage::openReel, this, [this](const QString& id) {
        editor_->open(id);
        goTo(editor_);
    });
    connect(home_, &HomePage::removeReel, this, &MainWindow::removeReel);
    connect(home_, &HomePage::downloadAll, this, &MainWindow::chooseDownloadFolder);
    connect(editor_, &EditorPage::chooseReels, this, &MainWindow::chooseReels);
    connect(editor_, &EditorPage::back, this, &MainWindow::goHome);

    QMenu* file = menuBar()->addMenu("File");
    file->addAction("Add Reels...", QKeySequence::Open, this, &MainWindow::chooseReels);
    file->addAction("Add Folder...", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O), this, &MainWindow::chooseFolder);
    file->addAction("Download Clean Reel...", QKeySequence::Save, this, [this] {
        if (pages_->currentWidget() == editor_) editor_->download();
    });
    file->addSeparator();
    file->addAction("Your Reels", QKeySequence(Qt::CTRL | Qt::Key_1), this, &MainWindow::goHome);
}

void MainWindow::goHome() {
    editor_->leave();
    goTo(home_);
}

void MainWindow::goTo(QWidget* page) {
    pages_->setCurrentWidget(page);
    // Nothing is outlined until someone uses the keyboard.
    page->setFocus();
}

void MainWindow::removeReel(const QString& id) {
    const Reel* reel = library_.find(id);
    if (!reel) return;
    if (queue_.isBusyWith(id)) {
        QMessageBox::information(this, "Still cleaning", "This reel is being cleaned or waiting for it. Wait until it is done, or cancel it first.");
        return;
    }
    const auto answer = QMessageBox::question(
        this, "Remove reel",
        "Remove \"" + reel->name() + "\" from StoryLab?\n\nIts clean copy inside StoryLab is deleted. Your original and "
        "anything you downloaded stay where they are.",
        QMessageBox::Cancel | QMessageBox::Yes, QMessageBox::Cancel);
    if (answer == QMessageBox::Yes) {
        editor_->forget(id);
        library_.remove(id);
    }
}

void MainWindow::chooseReels() {
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    addReels(QFileDialog::getOpenFileNames(this, "Choose reels", folder, "Videos (*.mp4 *.mov *.m4v *.mkv *.webm)"));
}

void MainWindow::chooseFolder() {
    const QString folder = QFileDialog::getExistingDirectory(
        this, "Choose a folder with reels", QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    if (!folder.isEmpty()) addReels({folder});
}

void MainWindow::chooseDownloadFolder() {
    const QString folder =
        QFileDialog::getExistingDirectory(this, "Choose where to save your clean reels", library_.choices().downloadFolder);
    if (folder.isEmpty()) return;
    Choices choices = library_.choices();
    choices.downloadFolder = folder;
    library_.setChoices(choices);
    downloadAll(folder);
}

void MainWindow::downloadAll(const QString& folder) {
    int saved = 0;
    QStringList problems;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const Reel& reel : library_.reels()) {
        if (!reel.isClean()) continue;
        const QString problem = library_.saveClean(reel.id, library_.freeName(reel.id, folder));
        if (problem.isEmpty()) ++saved;
        else problems << reel.name() + ": " + problem;
    }
    QApplication::restoreOverrideCursor();
    QString text = QString(saved == 1 ? "Saved %1 reel in %2." : "Saved %1 reels in %2.").arg(saved).arg(QDir(folder).dirName());
    if (!problems.isEmpty()) text += "\n" + problems.join("\n");
    home_->showMessage(text);
}

void MainWindow::addReels(const QStringList& files) {
    QStringList videos, problems, added;
    for (const QString& file : files) {
        if (!QFileInfo(file).isDir()) {
            videos << file;
            continue;
        }
        try {
            const auto found = storylab::videosIn(file.toStdString());
            if (found.empty()) problems << "There are no videos in " + QFileInfo(file).fileName() + ".";
            for (const auto& video : found) videos << QString::fromStdString(video.string());
        } catch (const storylab::Error& problem) {
            problems << QString::fromStdString(problem.what());
        }
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const QString& video : videos) {
        try {
            added << library_.add(video);
        } catch (const storylab::Error& problem) {
            problems << QString::fromStdString(problem.what());
        }
        // Show each one as it arrives, when there are many.
        if (videos.size() > 1) QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    }
    QApplication::restoreOverrideCursor();
    if (added.size() == 1) {
        editor_->open(added.first());
        goTo(editor_);
    } else if (added.size() > 1) {
        goHome();
    }
    if (!problems.isEmpty()) QMessageBox::warning(this, "Some files could not be added", problems.join("\n\n"));
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* event) {
    QStringList files;
    for (const QUrl& url : event->mimeData()->urls()) {
        if (url.isLocalFile()) files << url.toLocalFile();
    }
    event->acceptProposedAction();
    // Let the drop finish before doing work, or the other app waits for us.
    QMetaObject::invokeMethod(this, [this, files] { addReels(files); }, Qt::QueuedConnection);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (queue_.isBusy()) {
        const auto answer = QMessageBox::question(this, "Still cleaning", "Reels are still being cleaned. Stop and quit?",
                                                  QMessageBox::Cancel | QMessageBox::Yes, QMessageBox::Cancel);
        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        queue_.cancelAll();
    }
    event->accept();
}
