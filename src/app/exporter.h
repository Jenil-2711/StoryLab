#pragma once

#include <QObject>
#include <QString>
#include <QTemporaryDir>
#include <atomic>
#include <memory>
#include <thread>

#include "engine/export.h"

// Exports one project in the background, so the window never freezes.
class Exporter : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    ~Exporter() override;

    bool isBusy() const { return busy_; }
    // "pictures" holds the texts as pictures, and is deleted when it is done.
    void start(const storylab::Composition& video, const QString& output, std::shared_ptr<QTemporaryDir> pictures = {});
    void cancel() { stop_ = true; }

signals:
    void progress(double done);
    // "problem" is empty if it worked. "stopped" is true if someone cancelled it.
    void ended(const QString& output, const QString& problem, bool stopped);

private:
    std::thread worker_;
    std::atomic<bool> stop_{false};
    bool busy_ = false;
};
