#include "app/cleaner.h"

#include <QMetaObject>

#include "engine/clean.h"

Cleaner::~Cleaner() {
    stop_ = true;
    if (worker_.joinable()) worker_.join();
}

void Cleaner::start(const QString& id, const QString& input, const QString& output, bool cutEndCard,
                    bool removeWatermark) {
    if (isBusy()) return;
    if (worker_.joinable()) worker_.join();
    stop_ = false;
    current_ = id;

    worker_ = std::thread([=] {
        // Runs something back on the window's own thread.
        const auto tell = [this](auto action) { QMetaObject::invokeMethod(this, action, Qt::QueuedConnection); };
        const auto end = [&](auto action) {
            tell([this, action] {
                current_.clear();
                action();
            });
        };
        storylab::CleanOptions options;
        options.output = output.toStdString();
        options.keepEndCard = !cutEndCard;
        options.keepWatermark = !removeWatermark;
        options.progress = [&, shown = -1](double done) mutable {
            const int percent = int(done * 100);
            if (percent != shown) {
                shown = percent;
                tell([this, id, done] { emit progress(id, done); });
            }
            return !stop_;
        };
        try {
            const storylab::CleanResult result = storylab::cleanReel(input.toStdString(), options);
            if (result.cleaned) {
                end([=] { emit finished(id, output, result.secondsCut, result.watermarkRemoved); });
            } else {
                end([=] { emit nothingToClean(id); });
            }
        } catch (const storylab::Cancelled&) {
            end([=] { emit cancelled(id); });
        } catch (const std::exception& problem) {
            const QString text = QString::fromStdString(problem.what());
            end([=] { emit failed(id, text); });
        }
    });
}
