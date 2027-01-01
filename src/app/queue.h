#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include "app/cleaner.h"

class Library;

// The reels waiting to be cleaned, one after another. If one fails, the rest
// still go on.
class Queue : public QObject {
    Q_OBJECT
public:
    enum class Step { Waiting, Working, Cleaned, Nothing, Failed, Stopped };
    struct Item {
        QString id, name;
        Step step = Step::Waiting;
        double done = 0;  // from 0 to 1
        QString problem;
    };

    explicit Queue(Library* library, QObject* parent = nullptr);

    // Adds reels at the end. Reels that are already waiting are not added twice.
    void add(const QStringList& ids);
    void cancel(const QString& id);
    void cancelAll();

    bool isBusy() const;
    bool isBusyWith(const QString& id) const;  // waiting or being cleaned
    const QVector<Item>& items() const { return items_; }
    const Item* find(const QString& id) const;
    int count(Step step) const;
    double done() const;  // all of them together, from 0 to 1
    void forget();        // clears the results of the last round

signals:
    void changed();                  // anything, also just progress
    void ended(const QString& id);   // this reel is done, whatever the result
    void allEnded();

private:
    void startNext();
    void end(const QString& id, Step step, const QString& problem = {});
    Item* item(const QString& id);

    Library* library_;
    Cleaner cleaner_;
    QVector<Item> items_;
};
