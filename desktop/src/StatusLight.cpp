#include "StatusLight.h"

#include <QPainter>

namespace {
constexpr int lamp = 10, gap = 5;
}

StatusLight::StatusLight(const QString &name, const QColor &color, const QString &toolTip, QWidget *parent)
    : QWidget(parent), name(name), color(color) {
    setToolTip(toolTip);
    setAccessibleName(name + QStringLiteral(": off"));
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void StatusLight::set(bool on) {
    if (on == lit) return;
    lit = on;
    setAccessibleName(name + (lit ? QStringLiteral(": on") : QStringLiteral(": off")));
    update();
}

QSize StatusLight::sizeHint() const {
    return {lamp + gap + fontMetrics().horizontalAdvance(name) + 2, fontMetrics().height() + 2};
}

void StatusLight::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor text = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
    painter.setPen(QPen(lit ? color.darker(130) : palette().color(QPalette::Disabled, QPalette::WindowText), 1));
    painter.setBrush(lit ? QBrush(color) : QBrush(Qt::NoBrush));
    painter.drawEllipse(QRectF(0.5, (height() - lamp) / 2.0 + 0.5, lamp - 1, lamp - 1));
    painter.setPen(text);
    painter.drawText(rect().adjusted(lamp + gap, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, name);
}
