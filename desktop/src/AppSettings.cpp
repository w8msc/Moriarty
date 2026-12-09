#include "AppSettings.h"

namespace {

QString appearanceName(Appearance appearance) {
    switch (appearance) {
    case Appearance::Light: return QStringLiteral("light");
    case Appearance::Dark: return QStringLiteral("dark");
    case Appearance::System: break;
    }
    return QStringLiteral("system");
}

Appearance appearanceNamed(const QString &name) {
    if (name == "light") return Appearance::Light;
    if (name == "dark") return Appearance::Dark;
    return Appearance::System;
}

}  // namespace

AppSettings::AppSettings(std::unique_ptr<QSettings> store, QObject *parent)
    : QObject(parent), store(store ? std::move(store) : std::make_unique<QSettings>()) {
    call = this->store->value("myCall").toString();
    gridSquare = this->store->value("grid").toString();
    stopBits = this->store->value("twoStopBits", false).toBool();
    chosenPort = this->store->value("port").toString();
    colors = appearanceNamed(this->store->value("appearance").toString());
    const QList<Macro> &starters = starterMacros();
    for (int i = 0; i < starters.size(); ++i) {
        saved.append({this->store->value(QStringLiteral("macroLabel%1").arg(i), starters[i].label).toString(),
                      this->store->value(QStringLiteral("macroMessage%1").arg(i), starters[i].message).toString()});
    }
}

bool AppSettings::updateCall(const QString &text) {
    const QString value = text.trimmed().toUpper();
    if (!value.isEmpty() && !isValidCall(value)) return false;
    call = value;
    store->setValue("myCall", value);
    emit changed();
    return true;
}

bool AppSettings::updateGrid(const QString &text) {
    const QString value = text.trimmed().toUpper();
    if (!value.isEmpty() && !isValidGrid(value)) return false;
    gridSquare = value;
    store->setValue("grid", value);
    emit changed();
    return true;
}

void AppSettings::setTwoStopBits(bool two) {
    stopBits = two;
    store->setValue("twoStopBits", two);
    emit changed();
}

void AppSettings::setPort(const QString &port) {
    chosenPort = port;
    store->setValue("port", port);
    emit changed();
}

void AppSettings::setAppearance(Appearance appearance) {
    colors = appearance;
    store->setValue("appearance", appearanceName(appearance));
    emit changed();
}

void AppSettings::updateMacro(int index, const Macro &macro) {
    saved[index] = macro;
    store->setValue(QStringLiteral("macroLabel%1").arg(index), macro.label);
    store->setValue(QStringLiteral("macroMessage%1").arg(index), macro.message);
    emit changed();
}
