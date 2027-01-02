#pragma once

#include <QWidget>
#include <functional>

class QLabel;
class QSlider;

// A name, a slider and its value, in one row. One drag of the slider is one
// change: began() comes first, then moved() many times, and then ended().
class Dial : public QWidget {
    Q_OBJECT
public:
    // "show" turns a value of the slider into words.
    Dial(const QString& name, int least, int most, std::function<QString(int)> show, QWidget* parent = nullptr);

    void setValue(int value);  // without telling anyone
    int value() const;
    QSlider* slider() const { return slider_; }

signals:
    void began();
    void moved(int value);
    void ended();

private:
    void showValue();

    QSlider* slider_;
    QLabel* words_;
    std::function<QString(int)> show_;
};
