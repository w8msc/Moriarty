#include "Adif.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace {

/// .adi files are plain ASCII: accents are dropped, and anything else that doesn't fit.
QByteArray ascii(const QString &text) {
    QByteArray result;
    for (QChar c : text.normalized(QString::NormalizationForm_KD))
        if (c.unicode() >= 32 && c.unicode() < 127) result.append(char(c.unicode()));
    return result.trimmed();
}

QByteArray field(const char *name, const QString &text) {
    const QByteArray value = ascii(text);
    if (value.isEmpty()) return {};
    return QByteArray("<") + name + ':' + QByteArray::number(value.size()) + '>' + value + ' ';
}

QByteArray header() {
    return "Moriarty log\n" + field("ADIF_VER", QStringLiteral("3.1.4")) +
           field("PROGRAMID", QStringLiteral("Moriarty")) +
           field("PROGRAMVERSION", QStringLiteral(MORIARTY_VERSION)) + "<EOH>\n";
}

}  // namespace

const QStringList &adifBands() {
    static const QStringList bands = {"160m", "80m", "60m", "40m", "30m", "20m", "17m",
                                      "15m",  "12m", "10m", "6m",  "4m",  "2m",  "70cm"};
    return bands;
}

QByteArray adifRecord(const Qso &qso) {
    const QDateTime utc = qso.time.toUTC();
    bool isNumber = false;
    const int numberReceived = qso.exchangeReceived.trimmed().toInt(&isNumber);
    return field("CALL", qso.station) + field("QSO_DATE", utc.toString(QStringLiteral("yyyyMMdd"))) +
           field("TIME_ON", utc.toString(QStringLiteral("HHmmss"))) + field("BAND", qso.band) +
           field("MODE", QStringLiteral("CW")) + field("RST_SENT", qso.rstSent) +
           field("RST_RCVD", qso.rstReceived) + field("NAME", qso.name) +
           field("STX", qso.numberSent ? QString::number(*qso.numberSent) : QString()) +
           (isNumber && numberReceived >= 0 ? field("SRX", QString::number(numberReceived))
                                            : field("SRX_STRING", qso.exchangeReceived)) +
           field("STATION_CALLSIGN", qso.myCall) + field("MY_GRIDSQUARE", qso.myGrid) + "<EOR>\n";
}

std::optional<QString> appendToLog(const QString &path, const Qso &qso) {
    const QString shown = QDir::toNativeSeparators(path);
    if (!QFileInfo(path).dir().exists())
        return QStringLiteral("The log folder doesn't exist: %1").arg(QDir::toNativeSeparators(QFileInfo(path).path()));
    QFile file(path);
    if (!file.open(QIODevice::Append)) return QStringLiteral("Couldn't open %1: %2").arg(shown, file.errorString());
    // One write, so that a contact is never left half in the file by a later failure.
    const QByteArray data = (file.size() == 0 ? header() : QByteArray()) + adifRecord(qso);
    if (file.write(data) != data.size() || !file.flush())
        return QStringLiteral("Couldn't write to %1: %2").arg(shown, file.errorString());
    return std::nullopt;
}
