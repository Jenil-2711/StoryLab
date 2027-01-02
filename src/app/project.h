#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QVector>
#include <functional>

#include "app/text_art.h"
#include "engine/export.h"

// A piece of a reel on the timeline. "start" and "end" are seconds in the reel.
struct ProjectClip {
    QString reel;  // its id in the library
    double start = 0;
    double end = 0;
    storylab::Fit fit = storylab::Fit::ShowAll;
    bool muted = false;
    double volume = 1, fadeIn = 0, fadeOut = 0;

    double length() const { return end - start; }
    double loudness() const { return muted ? 0 : volume; }
    bool operator==(const ProjectClip& other) const;
};

// A piece of a song under the video.
struct ProjectMusic {
    QString file;
    double start = 0, end = 0;  // seconds in the song
    double at = 0;              // when it begins in the video
    double volume = 0.8, fadeIn = 1, fadeOut = 1;

    double length() const { return end - start; }
    bool operator==(const ProjectMusic& other) const;
};

// Everything in a project.
struct Content {
    QVector<ProjectClip> clips;
    QVector<TextItem> texts;
    QVector<ProjectMusic> music;
    double reelsVolume = 1;  // of all reels together

    bool operator==(const Content& other) const;
    bool isEmpty() const { return clips.isEmpty() && texts.isEmpty() && music.isEmpty(); }
};

// What is in one project, and every step back.
class Edit {
public:
    static constexpr double kShortest = 0.1;  // seconds

    explicit Edit(const Content& content = {}) : now_(content) {}

    const Content& content() const { return now_; }
    const QVector<ProjectClip>& clips() const { return now_.clips; }
    const QVector<TextItem>& texts() const { return now_.texts; }
    const QVector<ProjectMusic>& music() const { return now_.music; }
    double length() const;
    double startOf(int index) const;  // where a clip begins in the finished video
    // Which clip is shown at a moment, or -1 if there are none. "inside" receives how far into it.
    int at(double time, double* inside = nullptr) const;

    void insert(int index, const ProjectClip& clip);
    void remove(int index);
    void move(int from, int to);  // "to" is its place afterwards
    bool split(double time);      // false: too close to the end of a clip
    void setFit(int index, storylab::Fit fit);

    // Any other change, as one step back.
    void change(const std::function<void(Content&)>& how);

    // Dragging changes something many times, but is one step back. Call begin()
    // once, and then trim() or adjust() as often as needed.
    void begin();
    void adjust(const std::function<void(Content&)>& how);
    void trim(int index, double start, double end, double reelLength);

    bool canUndo() const { return !undo_.isEmpty(); }
    bool canRedo() const { return !redo_.isEmpty(); }
    void undo();
    void redo();

private:
    void remember();

    Content now_;
    QVector<Content> undo_, redo_;
};

struct Project {
    QString id;
    QString name;
    QDateTime changed;
    Content content;

    double length() const { return Edit(content).length(); }
};

// Keeps all projects, each in its own small file. A project only says which
// pieces of which reels it uses, so it takes almost no space.
class Projects : public QObject {
    Q_OBJECT
public:
    explicit Projects(const QString& folder, QObject* parent = nullptr);

    const QVector<Project>& all() const { return projects_; }  // last changed first
    const Project* find(const QString& id) const;

    QString create();
    void rename(const QString& id, const QString& name);
    bool setContent(const QString& id, const Content& content);  // false: could not be saved
    void remove(const QString& id);
    // The names of the projects that use a reel.
    QStringList usedBy(const QString& reel) const;

signals:
    void changed();

private:
    void load();
    bool save(const Project& project) const;
    void sort();
    Project* edit(const QString& id);

    QString folder_;
    QVector<Project> projects_;
};
