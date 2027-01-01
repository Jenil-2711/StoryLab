#pragma once

#include <QStringList>
#include <QWidget>

class Library;
class QGridLayout;
class QLabel;

// The first screen: a big card to add reels, and the reels added before.
class HomePage : public QWidget {
    Q_OBJECT
public:
    explicit HomePage(Library* library, QWidget* parent = nullptr);

signals:
    void chooseReels();
    void openReel(const QString& id);
    void removeReel(const QString& id);

protected:
    void resizeEvent(QResizeEvent*) override;

private:
    void refresh();
    void arrange();

    Library* library_;
    QLabel* count_;
    QLabel* empty_;
    QWidget* grid_;
    QGridLayout* layout_;
    QList<QWidget*> cards_;
};
