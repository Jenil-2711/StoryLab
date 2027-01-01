#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QVector>

#include "engine/export.h"

// A piece of a reel on the timeline. "start" and "end" are seconds in the reel.
struct ProjectClip {
    QString reel;  // its id in the library
    double start = 0;
    double end = 0;
    storylab::Fit fit = storylab::Fit::ShowAll;

    double length() const { return end - start; }
    bool operator==(const ProjectClip& other) const {
        return reel == other.reel && start == other.start && end == other.end && fit == other.fit;
    }
};

// The clips of one project, in order, and every step back.
class Edit {
public:
    static constexpr double kShortest = 0.1;  // seconds

    explicit Edit(const QVector<ProjectClip>& clips = {}) : clips_(clips) {}

    const QVector<ProjectClip>& clips() const { return clips_; }
    double length() const;
    double startOf(int index) const;  // where a clip begins in the finished video
    // Which clip is shown at a moment, or -1 if there are none. "inside" receives how far into it.
    int at(double time, double* inside = nullptr) const;

    void insert(int index, const ProjectClip& clip);
    void remove(int index);
    void move(int from, int to);  // "to" is its place afterwards
    bool split(double time);      // false: too close to the end of a clip
    void setFit(int index, storylab::Fit fit);

    // Trimming changes the clip many times while someone drags, but is one step
    // back. Call beginTrim() once, and then trim() as often as needed.
    void beginTrim();
    void trim(int index, double start, double end, double reelLength);

    bool canUndo() const { return !undo_.isEmpty(); }
    bool canRedo() const { return !redo_.isEmpty(); }
    void undo();
    void redo();

private:
    void remember();

    QVector<ProjectClip> clips_;
    QVector<QVector<ProjectClip>> undo_, redo_;
};

struct Project {
    QString id;
    QString name;
    QDateTime changed;
    QVector<ProjectClip> clips;

    double length() const { return Edit(clips).length(); }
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
    bool setClips(const QString& id, const QVector<ProjectClip>& clips);  // false: could not be saved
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
