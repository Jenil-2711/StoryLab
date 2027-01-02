#pragma once

#include <QStringList>
#include <QWidget>
#include <functional>

class Library;
class QGridLayout;
class QLabel;
class QProgressBar;
class QPushButton;
class Queue;
class Card;
class Projects;

// The first screen: start something new, or go on with a project or a reel.
class HomePage : public QWidget {
    Q_OBJECT
public:
    HomePage(Library* library, Queue* queue, Projects* projects, QWidget* parent = nullptr);

    void showMessage(const QString& text);  // in the banner, until something else happens
    void showReels();
    void showProjects();

signals:
    void chooseReels();
    void openReel(const QString& id);
    void createProject();
    void showWelcome();
    void openProject(const QString& id);
    void removeProject(const QString& id);
    void removeReel(const QString& id);
    void downloadAll();

protected:
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;

private:
    void refresh();
    void arrange();
    void refreshQueue();
    void addCard(Card* card, const std::function<void()>& open, const QString& removeText, const std::function<void()>& remove);

    Library* library_;
    Queue* queue_;
    Projects* projects_;
    QPushButton* cleanAll_;
    QPushButton* downloadAll_;
    QWidget* banner_;
    QLabel* bannerText_;
    QProgressBar* bannerProgress_;
    QPushButton* bannerCancel_;
    QPushButton* bannerClose_;
    QString message_;
    bool stale_ = false;
    QPushButton* newProject_;
    QPushButton* cleanReels_;
    QPushButton* projectsTab_;
    QPushButton* reelsTab_;
    QLabel* empty_;
    QWidget* grid_;
    QGridLayout* layout_;
    QList<Card*> cards_;
};
