#include "app/library.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>
#include <cmath>

#include "app/pictures.h"
#include "engine/video_info.h"

QString Reel::name() const { return QFileInfo(original).completeBaseName(); }

Library::Library(const QString& folder, QObject* parent) : QObject(parent), folder_(folder) {
    QDir().mkpath(folder_);
    load();
    const QSettings saved(folder_ + "/choices.ini", QSettings::IniFormat);
    choices_.cutEndCard = saved.value("cutEndCard", true).toBool();
    choices_.removeWatermark = saved.value("removeWatermark", true).toBool();
    choices_.method = storylab::Method(std::clamp(saved.value("method", 0).toInt(), 0, 2));
    choices_.snapToBeat = saved.value("snapToBeat", true).toBool();
    choices_.songs = saved.value("songs").toStringList();
    choices_.welcomed = saved.value("welcomed", false).toBool();
    choices_.downloadFolder = saved.value("downloadFolder").toString();
    if (choices_.downloadFolder.isEmpty() || !QDir(choices_.downloadFolder).exists()) {
        choices_.downloadFolder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    }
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

void Library::setMarks(const QString& id, const std::vector<storylab::Mark>& marks) {
    for (Reel& reel : reels_) {
        if (reel.id == id) reel.marks = marks;
    }
    save();
}

void Library::setChoices(const Choices& choices) {
    choices_ = choices;
    QSettings saved(folder_ + "/choices.ini", QSettings::IniFormat);
    saved.setValue("cutEndCard", choices.cutEndCard);
    saved.setValue("removeWatermark", choices.removeWatermark);
    saved.setValue("method", int(choices.method));
    saved.setValue("snapToBeat", choices.snapToBeat);
    saved.setValue("songs", choices.songs);
    saved.setValue("welcomed", choices.welcomed);
    saved.setValue("downloadFolder", choices.downloadFolder);
}

QString Library::freeName(const QString& id, const QString& folder) const {
    const Reel* const reel = find(id);
    if (!reel) return {};
    const QString base = folder + "/" + reel->name() + "_clean", ending = "." + QFileInfo(reel->clean).suffix();
    QString file = base + ending;
    for (int n = 2; QFile::exists(file); ++n) file = base + "_" + QString::number(n) + ending;
    return file;
}

bool Library::owns(const QString& file) const {
    const QFileInfo target(file);
    return target.exists() && std::any_of(reels_.begin(), reels_.end(), [&](const Reel& reel) {
        return target == QFileInfo(reel.original) || target == QFileInfo(reel.clean);
    });
}

QString Library::saveClean(const QString& id, const QString& file) const {
    const Reel* const reel = find(id);
    if (!reel || !reel->isClean()) return "There is no clean reel to save yet.";
    const QFileInfo target(file);
    if (owns(file)) return "That is an original. Please choose another name, so it stays safe.";
    // The person already agreed in the dialog if this replaces a file. Copy
    // beside it first, so the old one is only replaced by a complete new one.
    const QString part = target.absolutePath() + "/." + target.fileName() + ".part";
    QFile::remove(part);
    if (!QFile::copy(reel->clean, part)) return "Could not save there. Is there enough space, and may StoryLab write there?";
    if (target.exists() && !QFile::remove(file)) {
        QFile::remove(part);
        return "Could not replace that file.";
    }
    if (!QFile::rename(part, file)) {
        QFile::remove(part);
        return "Could not save there.";
    }
    return {};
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
        for (const QJsonValue& one : entry["marks"].toArray()) {
            const QJsonObject box = one.toObject();
            storylab::Mark mark;
            mark.x = box["x"].toDouble();
            mark.y = box["y"].toDouble();
            mark.width = box["width"].toDouble();
            mark.height = box["height"].toDouble();
            mark.from = box["from"].toDouble();
            if (box.contains("to")) mark.to = box["to"].toDouble();
            reel.marks.push_back(mark);
        }
        reels_.append(reel);
    }
}

void Library::save() const {
    QJsonArray list;
    for (const Reel& reel : reels_) {
        QJsonArray marks;
        for (const storylab::Mark& mark : reel.marks) {
            QJsonObject box{{"x", mark.x}, {"y", mark.y}, {"width", mark.width}, {"height", mark.height}, {"from", mark.from}};
            if (std::isfinite(mark.to)) box["to"] = mark.to;  // JSON has no "forever"
            marks.append(box);
        }
        list.append(QJsonObject{{"id", reel.id},
                                {"original", reel.original},
                                {"clean", reel.clean},
                                {"added", reel.added.toString(Qt::ISODate)},
                                {"duration", reel.duration},
                                {"cleanDuration", reel.cleanDuration},
                                {"secondsCut", reel.secondsCut},
                                {"watermarkRemoved", reel.watermarkRemoved},
                                {"marks", marks}});
    }
    QSaveFile file(folder_ + "/reels.json");
    if (!file.open(QIODevice::WriteOnly)) return;
    file.write(QJsonDocument(list).toJson());
    file.commit();
}
