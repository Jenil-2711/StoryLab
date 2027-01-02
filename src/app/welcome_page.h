#pragma once

#include <QWidget>

class QLabel;
class QPushButton;
class Room;

// The first thing someone sees: a room at night, and the ways to begin.
class WelcomePage : public QWidget {
    Q_OBJECT
public:
    explicit WelcomePage(QWidget* parent = nullptr);

    Room* room() const { return room_; }

signals:
    void finished();  // go on without an account

protected:
    void resizeEvent(QResizeEvent*) override;

private:
    void colourWords();
    void light(QLabel* words);

    Room* room_;
    QWidget* column_;
    QLabel* tag_;
    QLabel* name_;
    QLabel* say_[3];
    QPushButton* signUp_;
    QPushButton* logIn_;
    QPushButton* without_;
    QLabel* note_;
};
