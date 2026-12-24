#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <optional>

/// One contact, always in CW.
struct Qso {
    QString station;
    QString name = {};
    QDateTime time = {};
    QString band = {};
    QString rstSent = {};
    QString rstReceived = {};
    std::optional<int> numberSent = {};
    QString exchangeReceived = {};
    QString myCall = {};
    QString myGrid = {};
};

/// The bands offered, with their ADIF names.
const QStringList &adifBands();

/// The contact as a line of an ADIF (.adi) file. Blank fields are left out.
QByteArray adifRecord(const Qso &qso);

/// Adds the contact to the end of the file, starting the file if there isn't one.
/// Returns what went wrong, or nothing.
std::optional<QString> appendToLog(const QString &path, const Qso &qso);
