#pragma once

#include <QDateTime>
#include <QImage>
#include <QObject>
#include <QString>
#include <QVector>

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

    QString name() const;
    bool isClean() const { return !clean.isEmpty(); }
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

    QImage thumbnail(const QString& id) const;

signals:
    void changed();

private:
    void load();
    void save() const;
    QString folderOf(const QString& id) const;

    QString folder_;
    QVector<Reel> reels_;  // newest first
};
