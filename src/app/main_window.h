#pragma once

#include <QMainWindow>

#include "app/library.h"
#include "app/project.h"
#include "app/queue.h"

class EditorPage;
class HomePage;
class ProjectPage;
class QStackedWidget;
class WelcomePage;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString& libraryFolder);

    // Adds videos, and all videos in folders. Opens it if there is only one. Says so if some could not be read.
    void addReels(const QStringList& files);
    void chooseReels();
    void chooseFolder();
    void chooseDownloadFolder();
    // Saves every clean reel in a folder, without replacing anything there.
    void downloadAll(const QString& folder);

    Library& library() { return library_; }
    Queue& queue() { return queue_; }
    HomePage* home() { return home_; }
    Projects& projects() { return projects_; }
    ProjectPage* project() { return project_; }
    void openProject(const QString& id);
    void showWelcome();
    WelcomePage* welcome() { return welcome_; }
    EditorPage* editor() { return editor_; }

protected:
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
    void closeEvent(QCloseEvent*) override;

private:
    void goHome();
    void goTo(QWidget* page);
    void removeReel(const QString& id);
    void removeProject(const QString& id);

    Library library_;
    Queue queue_;
    Projects projects_;
    QStackedWidget* pages_;
    HomePage* home_;
    EditorPage* editor_;
    ProjectPage* project_;
    WelcomePage* welcome_;
};
