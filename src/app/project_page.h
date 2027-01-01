#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QSet>
#include <QWidget>
#include <optional>
#include <vector>

#include "app/project.h"

class ClipTimeline;
class Exporter;
class Library;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class Stage;

// The screen for making a video out of clips: reels on the left, the video in
// the middle, the chosen clip on the right and the timeline below.
class ProjectPage : public QWidget {
    Q_OBJECT
public:
    ProjectPage(Library* library, Projects* projects, QWidget* parent = nullptr);

    void open(const QString& id);
    QString current() const { return id_; }
    void leave();

    void addReel(const QString& reel, int index = -1);  // -1: at the end
    void split();
    void removeClip();
    void undo();
    void redo();
    void chooseExport();
    void exportTo(const QString& file);

    const Edit& edit() const { return edit_; }
    Stage* stage() const { return stage_; }
    ClipTimeline* timeline() const { return timeline_; }
    Exporter* exporter() const { return exporter_; }

signals:
    void back();
    void chooseReels();

private:
    QWidget* buildTopBar();
    QWidget* buildReels();
    QWidget* buildStage();
    QWidget* buildPanel();
    QWidget* buildTimeline();

    // Call after every change: saves it and shows it. Goes to "position" if given.
    void changed(std::optional<double> position = {});
    void refreshReels();
    void refreshPanel();
    void showTime();
    void loadPictures(const QString& reel);
    std::optional<storylab::Clip> resolve(const ProjectClip& clip) const;  // nothing: the reel is gone
    void say(const QString& text, const char* kind = "quiet");

    Library* library_;
    Projects* projects_;
    Exporter* exporter_;
    QString id_;
    Edit edit_;
    QHash<QString, QString> pictured_;  // the file that the small pictures of a reel came from

    QLabel* saved_;
    QLineEdit* name_;
    QPushButton* export_;
    QListWidget* list_;
    Stage* stage_;
    QLabel* time_;
    QPushButton* play_;
    QWidget* clipBox_;
    QWidget* emptyBox_;
    QLabel* clipName_;
    QLabel* clipDetails_;
    QPushButton* showAll_;
    QPushButton* fill_;
    QProgressBar* progress_;
    QPushButton* cancel_;
    QLabel* message_;
    QPushButton* undo_;
    QPushButton* redo_;
    QPushButton* split_;
    QPushButton* delete_;
    ClipTimeline* timeline_;
    QElapsedTimer exporting_;
};
