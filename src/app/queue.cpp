#include "app/queue.h"

#include <algorithm>

#include "app/library.h"

Queue::Queue(Library* library, QObject* parent) : QObject(parent), library_(library) {
    connect(&cleaner_, &Cleaner::progress, this, [this](const QString& id, double done) {
        if (Item* working = item(id)) working->done = done;
        emit changed();
    });
    connect(&cleaner_, &Cleaner::finished, this, [this](const QString& id, const QString& output, double cut, bool removed) {
        library_->setClean(id, output, cut, removed);
        end(id, Step::Cleaned);
    });
    connect(&cleaner_, &Cleaner::nothingToClean, this, [this](const QString& id) { end(id, Step::Nothing); });
    connect(&cleaner_, &Cleaner::cancelled, this, [this](const QString& id) { end(id, Step::Stopped); });
    connect(&cleaner_, &Cleaner::failed, this,
            [this](const QString& id, const QString& problem) { end(id, Step::Failed, problem); });
}

Queue::Item* Queue::item(const QString& id) {
    const auto found = std::find_if(items_.begin(), items_.end(), [&](const Item& item) { return item.id == id; });
    return found == items_.end() ? nullptr : &*found;
}

const Queue::Item* Queue::find(const QString& id) const { return const_cast<Queue*>(this)->item(id); }

int Queue::count(Step step) const {
    return int(std::count_if(items_.begin(), items_.end(), [&](const Item& item) { return item.step == step; }));
}

bool Queue::isBusy() const { return count(Step::Waiting) + count(Step::Working) > 0; }

bool Queue::isBusyWith(const QString& id) const {
    const Item* const found = find(id);
    return found && (found->step == Step::Waiting || found->step == Step::Working);
}

double Queue::done() const {
    if (items_.isEmpty()) return 0;
    double total = 0;
    for (const Item& item : items_) total += item.step == Step::Waiting ? 0 : item.step == Step::Working ? item.done : 1;
    return total / double(items_.size());
}

void Queue::add(const QStringList& ids) {
    if (!isBusy()) items_.clear();
    for (const QString& id : ids) {
        const Reel* const reel = library_->find(id);
        if (!reel || isBusyWith(id)) continue;
        items_.erase(std::remove_if(items_.begin(), items_.end(), [&](const Item& item) { return item.id == id; }), items_.end());
        items_.append({id, reel->name(), Step::Waiting, 0, {}});
    }
    startNext();
    emit changed();
}

void Queue::startNext() {
    if (cleaner_.isBusy()) return;
    const auto next = std::find_if(items_.begin(), items_.end(), [](const Item& item) { return item.step == Step::Waiting; });
    if (next == items_.end()) return;
    const Reel* const reel = library_->find(next->id);
    if (!reel) {
        end(next->id, Step::Stopped);
        return;
    }
    next->step = Step::Working;
    const Choices choices = library_->choices();
    storylab::CleanOptions options;
    options.keepEndCard = !choices.cutEndCard;
    options.keepWatermark = !choices.removeWatermark;
    options.method = choices.method;
    options.marks = reel->marks;
    cleaner_.start(reel->id, reel->original, library_->placeForClean(reel->id), options);
}

void Queue::end(const QString& id, Step step, const QString& problem) {
    if (Item* const finished = item(id)) {
        finished->step = step;
        finished->problem = problem;
    }
    startNext();
    emit ended(id);
    emit changed();
    if (!isBusy()) emit allEnded();
}

void Queue::cancel(const QString& id) {
    Item* const found = item(id);
    if (!found) return;
    if (found->step == Step::Working) {
        cleaner_.cancel();
    } else if (found->step == Step::Waiting) {
        end(id, Step::Stopped);
    }
}

void Queue::cancelAll() {
    for (Item& item : items_) {
        if (item.step == Step::Waiting) item.step = Step::Stopped;
    }
    cleaner_.cancel();
    emit changed();
}

void Queue::forget() {
    if (isBusy()) return;
    items_.clear();
    emit changed();
}
