#include "app/exporter.h"

#include <QMetaObject>

Exporter::~Exporter() {
    stop_ = true;
    if (worker_.joinable()) worker_.join();
}

void Exporter::start(const storylab::Composition& video, const QString& output, std::shared_ptr<QTemporaryDir> pictures) {
    if (busy_) return;
    if (worker_.joinable()) worker_.join();
    stop_ = false;
    busy_ = true;
    worker_ = std::thread([this, video, output, pictures] {
        QString problem;
        bool stopped = false;
        try {
            storylab::exportVideo(video, output.toStdString(), [this, shown = -1](double done) mutable {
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
