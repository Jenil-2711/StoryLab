#include "app/dial.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>

Dial::Dial(const QString& name, int least, int most, std::function<QString(int)> show, QWidget* parent)
    : QWidget(parent), slider_(new QSlider(Qt::Horizontal)), words_(new QLabel), show_(std::move(show)) {
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(10);
    auto* label = new QLabel(name);
    label->setObjectName("quiet");
    label->setFixedWidth(62);
    words_->setObjectName("quiet");
    words_->setFixedWidth(42);
    words_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    slider_->setRange(least, most);
    slider_->setFocusPolicy(Qt::TabFocus);
    slider_->setAccessibleName(name);
    row->addWidget(label);
    row->addWidget(slider_, 1);
    row->addWidget(words_);
    connect(slider_, &QSlider::sliderPressed, this, &Dial::began);
    connect(slider_, &QSlider::sliderReleased, this, &Dial::ended);
    connect(slider_, &QSlider::valueChanged, this, [this](int value) {
        showValue();
        // With the keyboard or a click beside the handle, every step is a change of its own.
        const bool alone = !slider_->isSliderDown();
        if (alone) emit began();
        emit moved(value);
        if (alone) emit ended();
    });
    showValue();
}

void Dial::setValue(int value) {
    const QSignalBlocker quiet(slider_);
    slider_->setValue(value);
    showValue();
}

int Dial::value() const { return slider_->value(); }

void Dial::showValue() { words_->setText(show_(slider_->value())); }
