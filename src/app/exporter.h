#pragma once

#include <QObject>
#include <QString>
#include <atomic>
#include <thread>
#include <vector>

#include "engine/export.h"

// Exports one project in the background, so the window never freezes.
class Exporter : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    ~Exporter() override;

    bool isBusy() const { return busy_; }
    void start(const std::vector<storylab::Clip>& clips, const QString& output);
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
