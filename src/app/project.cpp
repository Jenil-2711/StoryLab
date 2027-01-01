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

namespace {

// Everything happens at whole frames, so that what you see is what you get.
double toFrame(double seconds) { return std::round(seconds * storylab::kExportRate) / storylab::kExportRate; }

constexpr int kStepsBack = 200;

}  // namespace

double Edit::length() const {
    double total = 0;
    for (const ProjectClip& clip : clips_) total += clip.length();
    return total;
}

double Edit::startOf(int index) const {
    double start = 0;
    for (int i = 0; i < index && i < clips_.size(); ++i) start += clips_[i].length();
    return start;
}

int Edit::at(double time, double* inside) const {
    double start = 0;
    for (int i = 0; i < clips_.size(); ++i) {
        const double length = clips_[i].length();
        // The last moment of the video belongs to the last clip.
        if (time < start + length - 1e-6 || i + 1 == clips_.size()) {
            if (inside) *inside = std::clamp(time - start, 0.0, length);
            return i;
        }
        start += length;
    }
    return -1;
}

void Edit::remember() {
    undo_.append(clips_);
    if (undo_.size() > kStepsBack) undo_.removeFirst();
    redo_.clear();
}

void Edit::insert(int index, const ProjectClip& clip) {
    ProjectClip whole = clip;
    whole.start = toFrame(clip.start);
    whole.end = std::floor(clip.end * storylab::kExportRate + 1e-6) / storylab::kExportRate;
    if (whole.length() < kShortest - 1e-6) return;
    remember();
    clips_.insert(std::clamp(index, 0, int(clips_.size())), whole);
}

void Edit::remove(int index) {
    if (index < 0 || index >= clips_.size()) return;
    remember();
    clips_.removeAt(index);
}

void Edit::move(int from, int to) {
    if (from < 0 || from >= clips_.size() || to < 0 || to >= clips_.size() || from == to) return;
    remember();
    clips_.move(from, to);
}

bool Edit::split(double time) {
    double inside = 0;
    const int index = at(time, &inside);
    if (index < 0) return false;
    inside = toFrame(inside);
    if (inside < kShortest - 1e-6 || clips_[index].length() - inside < kShortest - 1e-6) return false;
    remember();
    ProjectClip second = clips_[index];
    second.start += inside;
    clips_[index].end = second.start;
    clips_.insert(index + 1, second);
    return true;
}

void Edit::setFit(int index, storylab::Fit fit) {
    if (index < 0 || index >= clips_.size() || clips_[index].fit == fit) return;
    remember();
    clips_[index].fit = fit;
}

void Edit::beginTrim() { remember(); }

void Edit::trim(int index, double start, double end, double reelLength) {
    if (index < 0 || index >= clips_.size()) return;
    ProjectClip& clip = clips_[index];
    const double last = std::floor(reelLength * storylab::kExportRate + 1e-6) / storylab::kExportRate;
    // Only one end moves at a time, and it stops before it meets the other.
    if (start != clip.start) clip.start = toFrame(std::clamp(start, 0.0, std::max(0.0, clip.end - kShortest)));
    if (end != clip.end) clip.end = toFrame(std::clamp(end, clip.start + kShortest, std::max(last, clip.start + kShortest)));
}

void Edit::undo() {
    if (undo_.isEmpty()) return;
    redo_.append(clips_);
    clips_ = undo_.takeLast();
}

void Edit::redo() {
    if (redo_.isEmpty()) return;
    undo_.append(clips_);
    clips_ = redo_.takeLast();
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

bool Projects::setClips(const QString& id, const QVector<ProjectClip>& clips) {
    Project* const project = edit(id);
    if (!project) return false;
    if (project->clips == clips) return true;
    project->clips = clips;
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
        if (std::any_of(project.clips.begin(), project.clips.end(), [&](const ProjectClip& c) { return c.reel == reel; })) names << project.name;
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
            const ProjectClip clip{one["reel"].toString(), one["start"].toDouble(), one["end"].toDouble(),
                                   one["fill"].toBool() ? storylab::Fit::Fill : storylab::Fit::ShowAll};
            if (clip.start >= 0 && clip.length() > 0) project.clips.append(clip);
        }
        projects_.append(project);
    }
    sort();
}

bool Projects::save(const Project& project) const {
    QJsonArray clips;
    for (const ProjectClip& clip : project.clips) {
        clips.append(QJsonObject{{"reel", clip.reel}, {"start", clip.start}, {"end", clip.end}, {"fill", clip.fit == storylab::Fit::Fill}});
    }
    // The old file stays until the new one is complete.
    QSaveFile file(folder_ + "/" + project.id + ".json");
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.write(QJsonDocument(QJsonObject{{"name", project.name}, {"changed", project.changed.toString(Qt::ISODateWithMs)}, {"clips", clips}}).toJson());
    return file.commit();
}
