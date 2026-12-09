#pragma once

#include <QPushButton>

/// Send, or while sending, Stop with the progress shown behind it.
class SendButton : public QPushButton {
    Q_OBJECT

public:
    explicit SendButton(QWidget *parent = nullptr);
    void display(bool sending, double progress, int left);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    bool sending = false;
    double progress = 0;
    int left = 0;
};
