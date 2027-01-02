#pragma once

#include <QDateTime>
#include <QImage>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <vector>

#include "engine/clean.h"

// A reel that was added to StoryLab. The original stays where it is.
struct Reel {
    QString id;
    QString original;
    QString clean;  // empty until it was cleaned
    QDateTime added;
    double duration = 0;       // of the original
    double cleanDuration = 0;
    double secondsCut = 0;
    bool watermarkRemoved = false;
    std::vector<storylab::Mark> marks;  // drawn by hand; empty: find the watermark automatically

    QString name() const;
    bool isClean() const { return !clean.isEmpty(); }
    // The clean copy if there is one, or else the original.
    QString file() const { return isClean() ? clean : original; }
    double length() const { return isClean() ? cleanDuration : duration; }
};

// What to do with every reel. Remembered between visits.
struct Choices {
    bool cutEndCard = true;
    bool removeWatermark = true;
    storylab::Method method = storylab::Method::Rebuild;
    QString downloadFolder;
    bool welcomed = false;  // the welcome page was seen
    bool snapToBeat = true;
    QStringList songs;      // music that was added, newest first
};

// Remembers the reels between visits. It keeps the clean copies and small
// pictures in its own folder, and never touches the originals.
class Library : public QObject {
    Q_OBJECT
public:
    explicit Library(const QString& folder, QObject* parent = nullptr);

    const QVector<Reel>& reels() const { return reels_; }
    const Reel* find(const QString& id) const;

    // Adds a video and returns its id. Throws storylab::Error if it is not one.
    // A video that is already there is not added again.
    QString add(const QString& file);
    void remove(const QString& id);

    // Where the next clean copy of a reel should be saved.
    QString placeForClean(const QString& id) const;
    void setClean(const QString& id, const QString& file, double secondsCut, bool watermarkRemoved);

    void setMarks(const QString& id, const std::vector<storylab::Mark>& marks);

    QImage thumbnail(const QString& id) const;

    bool owns(const QString& file) const;  // true: an original, or one of our copies
    // Copies a clean reel to a file, and never over an original. Returns a
    // problem in plain words, or nothing.
    QString saveClean(const QString& id, const QString& file) const;
    // A name in a folder that is still free, such as "reel_clean_2.mp4".
    QString freeName(const QString& id, const QString& folder) const;

    const Choices& choices() const { return choices_; }
    void setChoices(const Choices& choices);

signals:
    void changed();

private:
    void load();
    void save() const;
    QString folderOf(const QString& id) const;

    QString folder_;
    QVector<Reel> reels_;  // newest first
    Choices choices_;
};
