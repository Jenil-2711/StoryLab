#pragma once

#include <QMainWindow>

#include "app/cleaner.h"
#include "app/library.h"

class EditorPage;
class HomePage;
class QStackedWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString& libraryFolder);

    // Adds videos and opens the first one. Says so if some could not be read.
    void addReels(const QStringList& files);
    void chooseReels();

    Library& library() { return library_; }
    Cleaner& cleaner() { return cleaner_; }
    EditorPage* editor() { return editor_; }

protected:
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
    void closeEvent(QCloseEvent*) override;

private:
    void goHome();
    void goTo(QWidget* page);
    void removeReel(const QString& id);

    Library library_;
    Cleaner cleaner_;
    QStackedWidget* pages_;
    HomePage* home_;
    EditorPage* editor_;
};
