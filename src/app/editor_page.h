#pragma once

#include <QElapsedTimer>
#include <QString>
#include <QWidget>
#include <functional>
#include <vector>

#include "engine/marks.h"

class Library;
class Player;
class QComboBox;
class QVBoxLayout;
class Queue;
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
    EditorPage(Library* library, Queue* queue, QWidget* parent = nullptr);

    void open(const QString& id);
    QString current() const { return id_; }
    void leave();
    void forget(const QString& id);  // lets go of a reel that is about to be removed

    void quickClean();
    void download();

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
    void refreshMarks();
    void setDrawing(bool drawing);
    void changeMarks(const std::function<void(std::vector<storylab::Mark>&)>& change);
    void saveChoices();
    void say(const QString& text, const char* kind = "quiet");

    Library* library_;
    Queue* queue_;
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
    QComboBox* method_;
    QPushButton* byHand_;
    QLabel* markHint_;
    QVBoxLayout* markRows_;
    bool drawing_ = false;
    QPushButton* clean_;
    QPushButton* cancel_;
    QProgressBar* progress_;
    QLabel* message_;
    Timeline* timeline_;
    int pictureRequest_ = 0;
    QElapsedTimer cleaning_;
    double startedAt_ = 0;  // how far it was when the clock started
    QString saved_;         // what was downloaded last
};
