#pragma once

#include <QStringList>
#include <QWidget>

class Library;
class QGridLayout;
class QLabel;
class QProgressBar;
class QPushButton;
class Queue;
class ReelCard;

// The first screen: a big card to add reels, and the reels added before.
class HomePage : public QWidget {
    Q_OBJECT
public:
    explicit HomePage(Library* library, Queue* queue, QWidget* parent = nullptr);

    void showMessage(const QString& text);  // in the banner, until something else happens

signals:
    void chooseReels();
    void openReel(const QString& id);
    void removeReel(const QString& id);
    void downloadAll();

protected:
    void resizeEvent(QResizeEvent*) override;

private:
    void refresh();
    void arrange();
    void refreshQueue();


    Library* library_;
    Queue* queue_;
    QPushButton* cleanAll_;
    QPushButton* downloadAll_;
    QWidget* banner_;
    QLabel* bannerText_;
    QProgressBar* bannerProgress_;
    QPushButton* bannerCancel_;
    QPushButton* bannerClose_;
    QString message_;
    QWidget* start_;
    QLabel* count_;
    QLabel* empty_;
    QWidget* grid_;
    QGridLayout* layout_;
    QList<ReelCard*> cards_;
};
