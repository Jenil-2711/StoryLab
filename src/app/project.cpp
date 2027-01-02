#include "app/project.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <tuple>

namespace {

// Everything happens at whole frames, so that what you see is what you get.
double toFrame(double seconds) { return std::round(seconds * storylab::kExportRate) / storylab::kExportRate; }

constexpr int kStepsBack = 200;

}  // namespace

bool ProjectClip::operator==(const ProjectClip& other) const {
    const auto all = [](const ProjectClip& c) { return std::tie(c.reel, c.start, c.end, c.fit, c.muted, c.volume, c.fadeIn, c.fadeOut); };
    return all(*this) == all(other);
}

bool ProjectMusic::operator==(const ProjectMusic& other) const {
    const auto all = [](const ProjectMusic& m) { return std::tie(m.file, m.start, m.end, m.at, m.volume, m.fadeIn, m.fadeOut); };
    return all(*this) == all(other);
}

bool Content::operator==(const Content& other) const {
    return clips == other.clips && texts == other.texts && music == other.music && reelsVolume == other.reelsVolume;
}

double Edit::length() const {
    double total = 0;
    for (const ProjectClip& clip : now_.clips) total += clip.length();
    return total;
}

double Edit::startOf(int index) const {
    double start = 0;
    for (int i = 0; i < index && i < now_.clips.size(); ++i) start += now_.clips[i].length();
    return start;
}

int Edit::at(double time, double* inside) const {
    double start = 0;
    for (int i = 0; i < now_.clips.size(); ++i) {
        const double length = now_.clips[i].length();
        // The last moment of the video belongs to the last clip.
        if (time < start + length - 1e-6 || i + 1 == now_.clips.size()) {
            if (inside) *inside = std::clamp(time - start, 0.0, length);
            return i;
        }
        start += length;
    }
    return -1;
}

void Edit::remember() {
    // Taking hold of something without changing it is not a step.
    if (undo_.isEmpty() || !(undo_.last() == now_)) undo_.append(now_);
    if (undo_.size() > kStepsBack) undo_.removeFirst();
    redo_.clear();
}

void Edit::change(const std::function<void(Content&)>& how) {
    remember();
    how(now_);
}

void Edit::begin() { remember(); }

void Edit::adjust(const std::function<void(Content&)>& how) { how(now_); }

void Edit::insert(int index, const ProjectClip& clip) {
    ProjectClip whole = clip;
    whole.start = toFrame(clip.start);
    whole.end = std::floor(clip.end * storylab::kExportRate + 1e-6) / storylab::kExportRate;
    if (whole.length() < kShortest - 1e-6) return;
    remember();
    now_.clips.insert(std::clamp(index, 0, int(now_.clips.size())), whole);
}

void Edit::remove(int index) {
    if (index < 0 || index >= now_.clips.size()) return;
    remember();
    now_.clips.removeAt(index);
}

void Edit::move(int from, int to) {
    if (from < 0 || from >= now_.clips.size() || to < 0 || to >= now_.clips.size() || from == to) return;
    remember();
    now_.clips.move(from, to);
}

bool Edit::split(double time) {
    double inside = 0;
    const int index = at(time, &inside);
    if (index < 0) return false;
    inside = toFrame(inside);
    if (inside < kShortest - 1e-6 || now_.clips[index].length() - inside < kShortest - 1e-6) return false;
    remember();
    ProjectClip second = now_.clips[index];
    second.start += inside;
    now_.clips[index].end = second.start;
    now_.clips.insert(index + 1, second);
    return true;
}

void Edit::setFit(int index, storylab::Fit fit) {
    if (index < 0 || index >= now_.clips.size() || now_.clips[index].fit == fit) return;
    remember();
    now_.clips[index].fit = fit;
}

void Edit::trim(int index, double start, double end, double reelLength) {
    if (index < 0 || index >= now_.clips.size()) return;
    ProjectClip& clip = now_.clips[index];
    const double last = std::floor(reelLength * storylab::kExportRate + 1e-6) / storylab::kExportRate;
    // Only one end moves at a time, and it stops before it meets the other.
    if (start != clip.start) clip.start = toFrame(std::clamp(start, 0.0, std::max(0.0, clip.end - kShortest)));
    if (end != clip.end) clip.end = toFrame(std::clamp(end, clip.start + kShortest, std::max(last, clip.start + kShortest)));
}

void Edit::undo() {
    while (!undo_.isEmpty() && undo_.last() == now_) undo_.removeLast();
    if (undo_.isEmpty()) return;
    redo_.append(now_);
    now_ = undo_.takeLast();
}

void Edit::redo() {
    if (redo_.isEmpty()) return;
    undo_.append(now_);
    now_ = redo_.takeLast();
}

Projects::Projects(const QString& folder, QObject* parent) : QObject(parent), folder_(folder) {
    QDir().mkpath(folder_);
    load();
}

const Project* Projects::find(const QString& id) const { return const_cast<Projects*>(this)->edit(id); }

Project* Projects::edit(const QString& id) {
    const auto found = std::find_if(projects_.begin(), projects_.end(), [&](const Project& p) { return p.id == id; });
    return found == projects_.end() ? nullptr : &*found;
}

void Projects::sort() {
    std::stable_sort(projects_.begin(), projects_.end(), [](const Project& a, const Project& b) { return a.changed > b.changed; });
}

QString Projects::create() {
    // "My video", "My video 2" and so on.
    QString name = "My video";
    const auto taken = [&] { return std::any_of(projects_.begin(), projects_.end(), [&](const Project& p) { return p.name == name; }); };
    for (int n = 2; taken(); ++n) name = QString("My video %1").arg(n);
    const Project project{QUuid::createUuid().toString(QUuid::WithoutBraces), name, QDateTime::currentDateTime(), {}};
    projects_.prepend(project);
    save(project);
    emit changed();
    return project.id;
}

void Projects::rename(const QString& id, const QString& name) {
    Project* const project = edit(id);
    if (!project || name.trimmed().isEmpty() || project->name == name.trimmed()) return;
    project->name = name.trimmed();
    save(*project);
    emit changed();
}

bool Projects::setContent(const QString& id, const Content& content) {
    Project* const project = edit(id);
    if (!project) return false;
    if (project->content == content) return true;
    project->content = content;
    project->changed = QDateTime::currentDateTime();
    const bool good = save(*project);
    sort();
    emit changed();
    return good;
}

void Projects::remove(const QString& id) {
    if (!find(id)) return;
    QFile::remove(folder_ + "/" + id + ".json");
    projects_.erase(std::remove_if(projects_.begin(), projects_.end(), [&](const Project& p) { return p.id == id; }), projects_.end());
    emit changed();
}

QStringList Projects::usedBy(const QString& reel) const {
    QStringList names;
    for (const Project& project : projects_) {
        if (std::any_of(project.content.clips.begin(), project.content.clips.end(), [&](const ProjectClip& c) { return c.reel == reel; })) names << project.name;
    }
    return names;
}

void Projects::load() {
    for (const QFileInfo& info : QDir(folder_).entryInfoList({"*.json"}, QDir::Files)) {
        // The name of the file is the id, so accept nothing else.
        if (QUuid::fromString(info.completeBaseName()).isNull()) continue;
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly)) continue;
        const QJsonObject entry = QJsonDocument::fromJson(file.readAll()).object();
        if (entry.isEmpty()) continue;
        Project project;
        project.id = info.completeBaseName();
        project.name = entry["name"].toString("My video");
        project.changed = QDateTime::fromString(entry["changed"].toString(), Qt::ISODateWithMs);
        for (const QJsonValue& value : entry["clips"].toArray()) {
            const QJsonObject one = value.toObject();
            ProjectClip clip;
            clip.reel = one["reel"].toString();
            clip.start = one["start"].toDouble();
            clip.end = one["end"].toDouble();
            clip.fit = one["fill"].toBool() ? storylab::Fit::Fill : storylab::Fit::ShowAll;
            clip.muted = one["muted"].toBool();
            clip.volume = std::clamp(one["volume"].toDouble(1), 0.0, 1.0);
            clip.fadeIn = std::max(0.0, one["fadeIn"].toDouble());
            clip.fadeOut = std::max(0.0, one["fadeOut"].toDouble());
            if (clip.start >= 0 && clip.length() > 0) project.content.clips.append(clip);
        }
        for (const QJsonValue& value : entry["texts"].toArray()) {
            const QJsonObject one = value.toObject();
            TextItem text;
            text.words = one["words"].toString();
            text.at = std::max(0.0, one["at"].toDouble());
            text.length = std::max(Edit::kShortest, one["length"].toDouble(3));
            text.x = one["x"].toDouble(0.5);
            text.y = one["y"].toDouble(0.5);
            text.size = one["size"].toInt(90);
            text.font = one["font"].toString();
            text.bold = one["bold"].toBool(true);
            text.italic = one["italic"].toBool();
            text.colour = QColor(one["colour"].toString("#ffffff"));
            text.outline = std::clamp(one["outline"].toInt(), 0, 60);
            text.back = one.contains("back") ? QColor(one["back"].toString()) : QColor();
            text.fadeIn = std::max(0.0, one["fadeIn"].toDouble());
            text.fadeOut = std::max(0.0, one["fadeOut"].toDouble());
            project.content.texts.append(text);
        }
        for (const QJsonValue& value : entry["music"].toArray()) {
            const QJsonObject one = value.toObject();
            const ProjectMusic music{one["file"].toString(), one["start"].toDouble(), one["end"].toDouble(), std::max(0.0, one["at"].toDouble()),
                                     std::clamp(one["volume"].toDouble(1), 0.0, 1.0), std::max(0.0, one["fadeIn"].toDouble()), std::max(0.0, one["fadeOut"].toDouble())};
            if (music.start >= 0 && music.length() > 0) project.content.music.append(music);
        }
        project.content.reelsVolume = std::clamp(entry["reelsVolume"].toDouble(1), 0.0, 1.0);
        projects_.append(project);
    }
    sort();
}

bool Projects::save(const Project& project) const {
    QJsonArray clips, texts, music;
    for (const ProjectClip& clip : project.content.clips) {
        clips.append(QJsonObject{{"reel", clip.reel}, {"start", clip.start}, {"end", clip.end}, {"fill", clip.fit == storylab::Fit::Fill},
                                 {"muted", clip.muted}, {"volume", clip.volume}, {"fadeIn", clip.fadeIn}, {"fadeOut", clip.fadeOut}});
    }
    for (const TextItem& text : project.content.texts) {
        QJsonObject one{{"words", text.words}, {"at", text.at}, {"length", text.length}, {"x", text.x}, {"y", text.y}, {"size", text.size},
                        {"font", text.font}, {"bold", text.bold}, {"italic", text.italic}, {"colour", text.colour.name()}, {"outline", text.outline},
                        {"fadeIn", text.fadeIn}, {"fadeOut", text.fadeOut}};
        if (text.back.isValid()) one["back"] = text.back.name();
        texts.append(one);
    }
    for (const ProjectMusic& one : project.content.music) {
        music.append(QJsonObject{{"file", one.file}, {"start", one.start}, {"end", one.end}, {"at", one.at}, {"volume", one.volume},
                                 {"fadeIn", one.fadeIn}, {"fadeOut", one.fadeOut}});
    }
    // The old file stays until the new one is complete.
    QSaveFile file(folder_ + "/" + project.id + ".json");
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.write(QJsonDocument(QJsonObject{{"name", project.name}, {"changed", project.changed.toString(Qt::ISODateWithMs)}, {"clips", clips}, {"texts", texts}, {"music", music},
                                        {"reelsVolume", project.content.reelsVolume}}).toJson());
    return file.commit();
}
