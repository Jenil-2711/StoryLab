#pragma once

#include <QElapsedTimer>
#include <QWidget>

class Cleaner;
class Library;
class Player;
class QCheckBox;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class Timeline;

// The working screen: your reels on the left, the video in the middle, Quick
// Clean on the right and the timeline below.
class EditorPage : public QWidget {
    Q_OBJECT
public:
    EditorPage(Library* library, Cleaner* cleaner, QWidget* parent = nullptr);

    void open(const QString& id);
    QString current() const { return id_; }
    void leave();
    void forget(const QString& id);  // lets go of a reel that is about to be removed

    void quickClean();
    void download();
    // Copies the clean reel to a file. Returns a problem in plain words, or nothing.
    QString saveTo(const QString& file) const;

signals:
    void back();
    void chooseReels();

private:
    QWidget* buildTopBar();
    QWidget* buildMedia();
    QWidget* buildPreview();
    QWidget* buildCleanPanel();
    QWidget* buildTimeline();

    void refreshList();
    void refreshPanel();
    void loadPictures();
    void say(const QString& text, const char* kind = "quiet");

    Library* library_;
    Cleaner* cleaner_;
    QString id_;

    QLabel* title_;
    QPushButton* download_;
    QListWidget* list_;
    Player* player_;
    QPushButton* play_;
    QLabel* time_;
    QPushButton* before_;
    QPushButton* after_;
    QCheckBox* endCard_;
    QCheckBox* watermark_;
    QPushButton* clean_;
    QPushButton* cancel_;
    QProgressBar* progress_;
    QLabel* message_;
    Timeline* timeline_;
    int pictureRequest_ = 0;
    QElapsedTimer cleaning_;
};
