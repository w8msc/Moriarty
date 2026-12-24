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

bool isKnobRange(int lowest, int highest) { return lowest >= 5 && lowest < highest && highest <= 60; }

bool isKnobInterval(int interval) { return interval >= 1 && interval <= 5; }

}  // namespace

AppSettings::AppSettings(std::unique_ptr<QSettings> store, QObject *parent)
    : QObject(parent), store(store ? std::move(store) : std::make_unique<QSettings>()) {
    call = this->store->value("myCall").toString();
    gridSquare = this->store->value("grid").toString();
    stopBits = this->store->value("twoStopBits", false).toBool();
    chosenPort = this->store->value("port").toString();
    colors = appearanceNamed(this->store->value("appearance").toString());
    const int savedLowest = this->store->value("knobLowest", lowest).toInt();
    const int savedHighest = this->store->value("knobHighest", highest).toInt();
    if (isKnobRange(savedLowest, savedHighest)) {
        lowest = savedLowest;
        highest = savedHighest;
    }
    const int savedInterval = this->store->value("knobInterval", interval).toInt();
    if (isKnobInterval(savedInterval)) interval = savedInterval;
    const int savedQso = this->store->value("qsoNumber", qso).toInt();
    if (savedQso >= 1 && savedQso <= maxQsoNumber) qso = savedQso;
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

bool AppSettings::setKnobRange(int newLowest, int newHighest) {
    if (!isKnobRange(newLowest, newHighest)) return false;
    lowest = newLowest;
    highest = newHighest;
    store->setValue("knobLowest", lowest);
    store->setValue("knobHighest", highest);
    emit changed();
    return true;
}

bool AppSettings::setKnobInterval(int newInterval) {
    if (!isKnobInterval(newInterval)) return false;
    interval = newInterval;
    store->setValue("knobInterval", interval);
    emit changed();
    return true;
}

bool AppSettings::setQsoNumber(int number) {
    if (number < 1 || number > maxQsoNumber) return false;
    qso = number;
    store->setValue("qsoNumber", qso);
    emit changed();
    return true;
}

void AppSettings::updateMacro(int index, const Macro &macro) {
    saved[index] = macro;
    store->setValue(QStringLiteral("macroLabel%1").arg(index), macro.label);
    store->setValue(QStringLiteral("macroMessage%1").arg(index), macro.message);
    emit changed();
}
