#include "app/main_window.h"

#include <QApplication>
#include <QCloseEvent>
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

MainWindow::MainWindow(const QString& libraryFolder) : library_(libraryFolder) {
    setWindowTitle("StoryLab");
    setMinimumSize(980, 640);
    resize(1280, 820);
    setAcceptDrops(true);

    pages_ = new QStackedWidget;
    home_ = new HomePage(&library_);
    editor_ = new EditorPage(&library_, &cleaner_);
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
    connect(editor_, &EditorPage::chooseReels, this, &MainWindow::chooseReels);
    connect(editor_, &EditorPage::back, this, &MainWindow::goHome);

    QMenu* file = menuBar()->addMenu("File");
    file->addAction("Add Reels...", QKeySequence::Open, this, &MainWindow::chooseReels);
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
    if (cleaner_.isBusy() && cleaner_.current() == id) {
        QMessageBox::information(this, "Still cleaning", "This reel is being cleaned. Wait until it is done, or cancel it first.");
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
    addReels(QFileDialog::getOpenFileNames(this, "Choose reels", folder, "Videos (*.mp4 *.mov *.m4v *.mkv)"));
}

void MainWindow::addReels(const QStringList& files) {
    QString first;
    QStringList problems;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const QString& file : files) {
        try {
            const QString id = library_.add(file);
            if (first.isEmpty()) first = id;
        } catch (const storylab::Error& problem) {
            problems << QString::fromStdString(problem.what());
        }
    }
    QApplication::restoreOverrideCursor();
    if (!first.isEmpty()) {
        editor_->open(first);
        goTo(editor_);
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
    if (cleaner_.isBusy()) {
        const auto answer = QMessageBox::question(this, "Still cleaning", "A reel is still being cleaned. Stop and quit?",
                                                  QMessageBox::Cancel | QMessageBox::Yes, QMessageBox::Cancel);
        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        cleaner_.cancel();
    }
    event->accept();
}
