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
#include "app/exporter.h"
#include "app/home_page.h"
#include "app/project_page.h"
#include "app/sounds.h"
#include "app/theme.h"
#include "app/welcome_page.h"
#include "engine/process.h"
#include "engine/video_info.h"

MainWindow::MainWindow(const QString& libraryFolder) : library_(libraryFolder), queue_(&library_), projects_(libraryFolder + "/projects") {
    setWindowTitle("StoryLab");
    setMinimumSize(980, 640);
    resize(1280, 820);
    setAcceptDrops(true);

    pages_ = new QStackedWidget;
    home_ = new HomePage(&library_, &queue_, &projects_);
    editor_ = new EditorPage(&library_, &queue_);
    pages_->addWidget(home_);
    project_ = new ProjectPage(&library_, &projects_);
    pages_->addWidget(editor_);
    pages_->addWidget(project_);
    welcome_ = new WelcomePage;
    pages_->addWidget(welcome_);
    setCentralWidget(pages_);
    goTo(home_);

    connect(home_, &HomePage::chooseReels, this, &MainWindow::chooseReels);
    connect(home_, &HomePage::openReel, this, [this](const QString& id) {
        editor_->open(id);
        goTo(editor_);
    });
    connect(home_, &HomePage::removeReel, this, &MainWindow::removeReel);
    connect(home_, &HomePage::downloadAll, this, &MainWindow::chooseDownloadFolder);
    connect(home_, &HomePage::showWelcome, this, &MainWindow::showWelcome);
    connect(welcome_, &WelcomePage::finished, this, [this] {
        Choices choices = library_.choices();
        choices.welcomed = true;
        library_.setChoices(choices);
        goHome();
    });
    connect(home_, &HomePage::createProject, this, [this] { openProject(projects_.create()); });
    connect(home_, &HomePage::openProject, this, &MainWindow::openProject);
    connect(home_, &HomePage::removeProject, this, &MainWindow::removeProject);
    connect(project_, &ProjectPage::back, this, &MainWindow::goHome);
    connect(project_, &ProjectPage::chooseReels, this, &MainWindow::chooseReels);
    connect(editor_, &EditorPage::chooseReels, this, &MainWindow::chooseReels);
    connect(editor_, &EditorPage::back, this, &MainWindow::goHome);

    QMenu* file = menuBar()->addMenu("File");
    file->addAction("New Project", QKeySequence::New, this, [this] {
        goHome();
        openProject(projects_.create());
    });
    file->addAction("Add Reels...", QKeySequence::Open, this, &MainWindow::chooseReels);
    file->addAction("Add Folder...", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O), this, &MainWindow::chooseFolder);
    file->addAction("Save Video...", QKeySequence::Save, this, [this] {
        if (pages_->currentWidget() == editor_) editor_->download();
        if (pages_->currentWidget() == project_) project_->chooseExport();
    });
    file->addSeparator();
    file->addAction("Home", QKeySequence(Qt::CTRL | Qt::Key_1), this, &MainWindow::goHome);
}

void MainWindow::goHome() {
    // Show the kind of thing that was just open.
    if (pages_->currentWidget() == project_) home_->showProjects();
    if (pages_->currentWidget() == editor_) home_->showReels();
    editor_->leave();
    project_->leave();
    goTo(home_);
}

void MainWindow::showWelcome() { goTo(welcome_); }

void MainWindow::goTo(QWidget* page) {
    pages_->setCurrentWidget(page);
    // Nothing is outlined until someone uses the keyboard.
    page->setFocus();
}

void MainWindow::openProject(const QString& id) {
    project_->open(id);
    goTo(project_);
}

void MainWindow::removeProject(const QString& id) {
    const Project* const project = projects_.find(id);
    if (!project) return;
    const auto answer = QMessageBox::question(this, "Delete project",
                                              "Delete \"" + project->name + "\"?\n\nYour reels and the videos you exported stay where they are.",
                                              QMessageBox::Cancel | QMessageBox::Yes, QMessageBox::Cancel);
    if (answer == QMessageBox::Yes) projects_.remove(id);
}

void MainWindow::removeReel(const QString& id) {
    const Reel* reel = library_.find(id);
    if (!reel) return;
    if (const QStringList used = projects_.usedBy(id); !used.isEmpty()) {
        QMessageBox::information(this, "This reel is in use", "\"" + reel->name() + "\" is used in " + used.join(", ") +
                                 ". Take its clips out of there first, so nothing goes missing.");
        return;
    }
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
    QStringList videos, problems, added, songs;
    for (const QString& file : files) {
        if (sounds::isSongName(file)) {
            songs << file;
            continue;
        }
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
    if (!songs.isEmpty()) {
        project_->addSongs(songs);
        if (pages_->currentWidget() != project_) problems << "The music is added. You can use it in a project, behind Music.";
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
    if (pages_->currentWidget() == project_) {
        // They now wait in the list beside the project.
    } else if (added.size() == 1) {
        editor_->open(added.first());
        goTo(editor_);
    } else if (added.size() > 1) {
        goHome();
        home_->showReels();
    }
    if (!problems.isEmpty()) QMessageBox::warning(this, "Adding files", problems.join("\n\n"));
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
    if (queue_.isBusy() || project_->exporter()->isBusy()) {
        const auto answer = QMessageBox::question(this, "Still busy", "A video is still being made. Stop and quit?",
                                                  QMessageBox::Cancel | QMessageBox::Yes, QMessageBox::Cancel);
        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        queue_.cancelAll();
        project_->exporter()->cancel();
    }
    event->accept();
}
