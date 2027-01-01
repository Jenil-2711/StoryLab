#include "app/library.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>

#include "app/pictures.h"
#include "engine/video_info.h"

QString Reel::name() const { return QFileInfo(original).completeBaseName(); }

Library::Library(const QString& folder, QObject* parent) : QObject(parent), folder_(folder) {
    QDir().mkpath(folder_);
    load();
}

const Reel* Library::find(const QString& id) const {
    const auto found = std::find_if(reels_.begin(), reels_.end(), [&](const Reel& reel) { return reel.id == id; });
    return found == reels_.end() ? nullptr : &*found;
}

QString Library::folderOf(const QString& id) const { return folder_ + "/" + id; }

QString Library::add(const QString& file) {
    const QString path = QFileInfo(file).absoluteFilePath();
    for (const Reel& reel : reels_) {
        if (reel.original == path) return reel.id;
    }
    const storylab::VideoInfo info = storylab::readVideoInfo(path.toStdString());
    Reel reel;
    reel.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    reel.original = path;
    reel.added = QDateTime::currentDateTime();
    reel.duration = info.duration;
    QDir().mkpath(folderOf(reel.id));
    pictures::at(path, std::min(1.0, info.duration / 2), 360).save(folderOf(reel.id) + "/picture.jpg", "JPG", 88);
    reels_.prepend(reel);
    save();
    emit changed();
    return reel.id;
}

void Library::remove(const QString& id) {
    if (id.isEmpty() || !find(id)) return;
    // Only this reel's folder with our own copies. The original is not in it.
    QDir(folderOf(id)).removeRecursively();
    reels_.erase(std::remove_if(reels_.begin(), reels_.end(), [&](const Reel& reel) { return reel.id == id; }), reels_.end());
    save();
    emit changed();
}

QString Library::placeForClean(const QString& id) const {
    const Reel* reel = find(id);
    if (!reel) return {};
    const QString ending = QFileInfo(reel->original).suffix();
    for (int n = 1;; ++n) {
        const QString file = QString("%1/clean-%2.%3").arg(folderOf(id)).arg(n).arg(ending.isEmpty() ? "mp4" : ending);
        if (!QFile::exists(file)) return file;
    }
}

void Library::setClean(const QString& id, const QString& file, double secondsCut, bool watermarkRemoved) {
    if (!QFile::exists(file)) return;
    for (Reel& reel : reels_) {
        if (reel.id != id) continue;
        if (reel.isClean() && reel.clean != file) QFile::remove(reel.clean);
        reel.clean = file;
        reel.secondsCut = secondsCut;
        reel.cleanDuration = std::max(0.0, reel.duration - secondsCut);
        reel.watermarkRemoved = watermarkRemoved;
        const QImage picture = pictures::at(file, std::min(1.0, reel.cleanDuration / 2), 360);
        if (!picture.isNull()) picture.save(folderOf(id) + "/picture.jpg", "JPG", 88);
    }
    save();
    emit changed();
}

QImage Library::thumbnail(const QString& id) const { return QImage(folderOf(id) + "/picture.jpg"); }

void Library::load() {
    QFile file(folder_ + "/reels.json");
    if (!file.open(QIODevice::ReadOnly)) return;
    for (const QJsonValue& value : QJsonDocument::fromJson(file.readAll()).array()) {
        const QJsonObject entry = value.toObject();
        Reel reel;
        reel.id = entry["id"].toString();
        // An id is the name of a folder, so accept nothing else.
        if (QUuid::fromString(reel.id).isNull()) continue;
        reel.original = entry["original"].toString();
        reel.clean = entry["clean"].toString();
        if (!QFile::exists(reel.clean)) reel.clean.clear();
        reel.added = QDateTime::fromString(entry["added"].toString(), Qt::ISODate);
        reel.duration = entry["duration"].toDouble();
        reel.cleanDuration = entry["cleanDuration"].toDouble();
        reel.secondsCut = entry["secondsCut"].toDouble();
        reel.watermarkRemoved = entry["watermarkRemoved"].toBool();
        reels_.append(reel);
    }
}

void Library::save() const {
    QJsonArray list;
    for (const Reel& reel : reels_) {
        list.append(QJsonObject{{"id", reel.id},
                                {"original", reel.original},
                                {"clean", reel.clean},
                                {"added", reel.added.toString(Qt::ISODate)},
                                {"duration", reel.duration},
                                {"cleanDuration", reel.cleanDuration},
                                {"secondsCut", reel.secondsCut},
                                {"watermarkRemoved", reel.watermarkRemoved}});
    }
    QSaveFile file(folder_ + "/reels.json");
    if (!file.open(QIODevice::WriteOnly)) return;
    file.write(QJsonDocument(list).toJson());
    file.commit();
}
