#pragma once

#include <QColor>
#include <QWidget>

/// A small lamp with a name beside it: filled when on, an outline when off.
class StatusLight : public QWidget {
    Q_OBJECT

public:
    StatusLight(const QString &name, const QColor &color, const QString &toolTip, QWidget *parent = nullptr);
    void set(bool lit);
    bool isLit() const { return lit; }
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString name;
    QColor color;
    bool lit = false;
};
