#include "SendButton.h"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>

SendButton::SendButton(QWidget *parent) : QPushButton(QStringLiteral("Send"), parent) {
    setToolTip(QStringLiteral("Stops right away while sending (Esc)"));
    setCursor(Qt::PointingHandCursor);
}

void SendButton::display(bool isSending, double fraction, int count) {
    sending = isSending;
    progress = std::clamp(fraction, 0.0, 1.0);
    left = count;
    setText(sending ? QStringLiteral("Stop") : QStringLiteral("Send"));
    setAccessibleDescription(sending ? QStringLiteral("%1 characters left").arg(left) : QString());
    update();
}

QSize SendButton::sizeHint() const { return {170, QPushButton::sizeHint().height() + 4}; }

void SendButton::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath shape;
    shape.addRoundedRect(bounds, 6, 6);
    painter.setClipPath(shape);

    const QPalette colors = palette();
    QColor red(220, 50, 47);
    if (sending) {
        red.setAlphaF(0.2);
        painter.fillRect(bounds, red);
        red.setAlphaF(0.45);
        painter.fillRect(QRectF(bounds.left(), bounds.top(), bounds.width() * progress, bounds.height()), red);
    } else {
        QColor back = colors.color(QPalette::Text);
        back.setAlphaF(isDown() ? 0.3 : 0.15);
        painter.fillRect(bounds, back);
    }
    if (hasFocus()) {
        painter.setPen(QPen(colors.color(QPalette::Highlight), 2));
        painter.drawPath(shape);
    }

    QColor ink = colors.color(QPalette::Text);
    if (!isEnabled()) ink.setAlphaF(0.4);
    painter.setPen(ink);
    const QRectF inside = bounds.adjusted(10, 0, -10, 0);
    painter.drawText(inside, Qt::AlignVCenter | Qt::AlignLeft, text());
    if (sending) painter.drawText(inside, Qt::AlignVCenter | Qt::AlignRight, QStringLiteral("%1 left").arg(left));
}
