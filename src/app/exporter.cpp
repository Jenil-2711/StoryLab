#include "app/exporter.h"

#include <QMetaObject>

Exporter::~Exporter() {
    stop_ = true;
    if (worker_.joinable()) worker_.join();
}

void Exporter::start(const std::vector<storylab::Clip>& clips, const QString& output) {
    if (busy_) return;
    if (worker_.joinable()) worker_.join();
    stop_ = false;
    busy_ = true;
    worker_ = std::thread([this, clips, output] {
        QString problem;
        bool stopped = false;
        try {
            storylab::exportVideo(clips, output.toStdString(), [this, shown = -1](double done) mutable {
                const int percent = int(done * 100);
                if (percent != shown) {
                    shown = percent;
                    QMetaObject::invokeMethod(this, [this, done] { emit progress(done); }, Qt::QueuedConnection);
                }
                return !stop_;
            });
        } catch (const storylab::Cancelled&) {
            stopped = true;
        } catch (const std::exception& error) {
            problem = QString::fromStdString(error.what());
        }
        QMetaObject::invokeMethod(this, [this, output, problem, stopped] {
            busy_ = false;
            emit ended(output, problem, stopped);
        }, Qt::QueuedConnection);
    });
}
