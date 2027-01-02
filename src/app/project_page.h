#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QSet>
#include <QWidget>
#include <optional>
#include <vector>

#include "app/project.h"
#include "app/sounds.h"

class ClipTimeline;
class Dial;
class Exporter;
class Library;
class QCheckBox;
class QFontComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;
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
    void addText(const TextItem& style);          // at the white line
    void addSongs(const QStringList& files);      // to the list of music
    void addMusic(const QString& file);           // to the video
    void split();
    void removeChosen();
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

protected:
    bool eventFilter(QObject* object, QEvent* event) override;

private:
    QWidget* buildTopBar();
    QWidget* buildSources();
    QWidget* buildTexts();
    QWidget* buildSongs();
    QWidget* buildStage();
    QWidget* buildPanel();
    QWidget* buildClipPanel();
    QWidget* buildTextPanel();
    QWidget* buildMusicPanel();
    QWidget* buildTimeline();

    // Call after every change: saves it and shows it. Goes to "position" if given.
    void changed(std::optional<double> position = {});
    // Shows a change without saving it yet, while something is being dragged.
    void adjust(const std::function<void(Content&)>& how);
    void showContent();
    // Ties a slider to one value. "how" puts it into the content.
    void tie(Dial* dial, const std::function<void(Content&, int)>& how);
    void changeText(const std::function<void(TextItem&)>& how);
    void refreshReels();
    void refreshSongs();
    void refreshPanel();
    void showTime();
    void loadPictures(const QString& reel);
    void loadSong(const QString& file);
    std::optional<storylab::Clip> resolve(const ProjectClip& clip) const;  // nothing: the reel is gone
    void say(const QString& text, const char* kind = "quiet");

    Library* library_;
    Projects* projects_;
    Exporter* exporter_;
    QString id_;
    Edit edit_;
    QHash<QString, Sound> songs_;       // by file
    QSet<QString> reading_;             // songs that are being read
    QHash<QString, QString> pictured_;  // the file that the small pictures of a reel came from

    QLabel* saved_;
    QLineEdit* name_;
    QPushButton* export_;
    QListWidget* list_;
    Stage* stage_;
    QLabel* time_;
    QPushButton* play_;
    QStackedWidget* sources_;
    QVBoxLayout* songRows_;
    QWidget* textBox_;
    QWidget* musicBox_;
    QPlainTextEdit* words_;
    QFontComboBox* font_;
    QPushButton* bold_;
    QPushButton* italic_;
    QVector<QPushButton*> colours_;
    QCheckBox* back_;
    Dial *size_, *outline_, *textIn_, *textOut_;
    bool typing_ = false;  // all letters typed in one go are one step back
    QLabel* songName_;
    QLabel* songDetails_;
    Dial *songVolume_, *songIn_, *songOut_, *reelsVolume_;
    QCheckBox* snap_;
    QCheckBox* sound_;
    Dial *clipVolume_, *clipIn_, *clipOut_;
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
