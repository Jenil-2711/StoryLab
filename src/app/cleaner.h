#pragma once

#include <QObject>
#include <QString>
#include <atomic>
#include <thread>

#include "engine/clean.h"

// Cleans one reel at a time in the background, so the window never freezes.
class Cleaner : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    ~Cleaner() override;

    bool isBusy() const { return !current_.isEmpty(); }
    QString current() const { return current_; }  // id of the reel being cleaned

    void start(const QString& id, const QString& input, const QString& output, storylab::CleanOptions options);
    void cancel() { stop_ = true; }

signals:
    void progress(const QString& id, double done);
    void finished(const QString& id, const QString& output, double secondsCut, bool watermarkRemoved);
    void nothingToClean(const QString& id);
    void failed(const QString& id, const QString& problem);
    void cancelled(const QString& id);

private:
    std::thread worker_;
    std::atomic<bool> stop_{false};
    QString current_;
};
