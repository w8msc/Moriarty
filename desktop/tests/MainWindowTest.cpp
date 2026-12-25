#include "AppSettings.h"
#include "MainWindow.h"
#include "SerialPort.h"
#include "SettingsDialog.h"
#include "StatusLight.h"

#include <QAction>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QTextLayout>

namespace {

class FakePort : public KeyerPort {
public:
    QByteArray received;
    bool write(const QByteArray &bytes) override {
        received += bytes;
        return true;
    }
    void close(bool) override {}
};

}  // namespace

/// Runs the real window, with no real keyer.
class MainWindowTest : public QObject {
    Q_OBJECT

    QTemporaryDir folder;
    std::unique_ptr<AppSettings> settings;
    QtScheduler scheduler;
    std::unique_ptr<WinKeyer> keyer;
    std::unique_ptr<MainWindow> window;

    QPushButton *macroButton(int index) {
        const QString key = QStringLiteral("F%1").arg(index + 1);
        for (QPushButton *button : window->findChildren<QPushButton *>())
            if (button->toolTip().section(QRegularExpression("[:\n]"), 0, 0) == key) return button;
        qFatal("No button for %s", qPrintable(key));
    }

    /// Sent straight to the button, because the offscreen platform doesn't turn a right-click
    /// into a context menu event. How a real display delivers it isn't covered.
    void rightClick(QPushButton *button) {
        const QPoint center = button->rect().center();
        QContextMenuEvent event(QContextMenuEvent::Mouse, center, button->mapToGlobal(center));
        QApplication::sendEvent(button, &event);
    }

    QString inputText() {
        for (QLineEdit *field : window->centralWidget()->findChildren<QLineEdit *>())
            if (field->placeholderText().startsWith("Type text")) return field->text();
        qFatal("No text box");
    }

    QLineEdit *box(const QString &name) {
        for (QLineEdit *field : window->findChildren<QLineEdit *>())
            if (field->accessibleName() == name) return field;
        qFatal("No box named %s", qPrintable(name));
    }

    QPushButton *button(const QString &text) {
        for (QPushButton *each : window->findChildren<QPushButton *>())
            if (each->text() == text) return each;
        qFatal("No button named %s", qPrintable(text));
    }

    QByteArray log() {
        QFile file(settings->logPath());
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    QList<MacroEditor *> editors() { return window->findChildren<MacroEditor *>(); }

private slots:
    void init() {
        const QString file = folder.filePath(QStringLiteral("%1.ini").arg(QTest::currentTestFunction()));
        settings = std::make_unique<AppSettings>(std::make_unique<QSettings>(file, QSettings::IniFormat));
        settings->setLogFolder(folder.path());  // never the real log
        settings->setLogName(QString(QTest::currentTestFunction()));
        keyer = std::make_unique<WinKeyer>(scheduler);
        window = std::make_unique<MainWindow>(*settings, *keyer);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
    }

    void cleanup() {
        window.reset();
        keyer.reset();
        settings.reset();
    }

    void rightClickEditsThatMacro() {
        settings->updateMacro(6, {"HI", "HI OM"});
        QVERIFY(macroButton(6)->isEnabled());
        rightClick(macroButton(6));
        QCOMPARE(editors().size(), 1);
        MacroEditor *editor = editors().first();
        QVERIFY(editor->isVisible() && !editor->isModal());  // Stop has to stay usable
        QCOMPARE(editor->windowTitle(), QString("Macro 7"));

        auto *message = editor->findChild<QPlainTextEdit *>();
        QCOMPARE(message->toPlainText(), QString("HI OM"));
        message->setPlainText("HELLO");
        editor->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
        QCOMPARE(settings->macros()[6].message, QString("HELLO"));
        QTRY_VERIFY(editors().isEmpty());
    }

    void messageShowsThreeRowsOfAHundred() {
        settings->updateMacro(0, {"LONG", QString("MMMM ").repeated(60)});
        rightClick(macroButton(0));
        MacroEditor *editor = editors().first();
        auto *message = editor->findChild<QPlainTextEdit *>();
        QTRY_COMPARE(message->document()->firstBlock().layout()->lineCount(), 3);
        QVERIFY(message->document()->firstBlock().layout()->lineAt(0).textLength() >= 100);
        QCOMPARE(message->verticalScrollBar()->maximum(), 0);  // all of it is visible
        message->selectAll();
        QApplication::clipboard()->setText("TU\nDE W1AW");
        message->paste();
        QCOMPARE(message->toPlainText(), QString("TU DE W1AW"));
        QTest::keyClick(message, Qt::Key_Return);  // saves
        QCOMPARE(settings->macros()[0].message, QString("TU DE W1AW"));
    }

    void rightClickWorksOnDisabledButtons() {
        settings->updateMacro(2, {"", ""});
        QVERIFY(!macroButton(2)->isEnabled());
        rightClick(macroButton(2));
        QCOMPARE(editors().size(), 1);
        QCOMPARE(editors().first()->windowTitle(), QString("Macro 3"));
    }

    void rightClickAgainKeepsUnsavedText() {
        rightClick(macroButton(0));
        QLineEdit *label = editors().first()->findChildren<QLineEdit *>().first();
        label->setText("NEW");
        rightClick(macroButton(0));
        QCOMPARE(editors().size(), 1);
        QCOMPARE(label->text(), QString("NEW"));
    }

    void functionKeysUseMacros() {
        settings->updateMacro(6, {"HI", "HI OM"});
        for (int i = 0; i < 10; ++i) QCOMPARE(macroButton(i)->shortcut(), QKeySequence(Qt::Key_F1 + i));
        window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(window.get()));
        QTest::keyClick(window.get(), Qt::Key_F7);
        QTRY_VERIFY(inputText().startsWith("HI OM"));
    }

    void knobIsSetUpInSettings() {
        SettingsDialog dialog(*settings, *keyer);
        dialog.show();
        QSpinBox *lowest = nullptr, *highest = nullptr, *interval = nullptr;
        for (QSpinBox *box : dialog.findChildren<QSpinBox *>())
            (box->accessibleName().contains("minimum")   ? lowest
             : box->accessibleName().contains("maximum") ? highest
                                                         : interval) = box;
        QVERIFY(lowest && highest && interval);
        QCOMPARE(interval->value(), 2);
        QCOMPARE(interval->minimum(), 1);
        QCOMPARE(interval->maximum(), 5);
        interval->setValue(4);
        QCOMPARE(settings->knobInterval(), 4);
        QCOMPARE(lowest->value(), 5);
        QCOMPARE(highest->value(), 40);
        highest->setValue(30);
        lowest->setValue(35);  // stops below the maximum
        QCOMPARE(lowest->value(), 29);
        QCOMPARE(settings->knobLowest(), 29);
        QCOMPARE(settings->knobHighest(), 30);
    }

    void lightsFollowTheKeyer() {
        auto lit = [&](const QString &name) {
            for (StatusLight *light : window->findChildren<StatusLight *>())
                if (light->accessibleName().startsWith(name)) return light->isLit();
            qFatal("No light");
        };
        auto port = std::make_shared<FakePort>();
        auto reply = [&](const char *bytes, int count) { keyer->onData(port.get(), QByteArray(bytes, count)); };
        keyer->connectTo(port);
        reply("\x17", 1);
        QVERIFY(!lit("Sending") && !lit("Paddle") && !lit("Text waiting"));
        keyer->send("E");
        reply("\xC4", 1);
        QVERIFY(lit("Sending") && !lit("Paddle") && lit("Text waiting"));
        reply("E\xC0", 2);
        QVERIFY(!lit("Sending") && !lit("Text waiting"));
        reply("\xC2\xC6\xC0", 3);  // over at once, but long enough to see
        QVERIFY(lit("Paddle"));
        QTRY_VERIFY(!lit("Paddle"));
        reply("\xC2", 1);
        QTest::qWait(700);
        QVERIFY(lit("Paddle"));  // for as long as it's used
        keyer->disconnect();
        QVERIFY(!lit("Paddle"));
    }

    void knobCheckboxTurnsItOff() {
        auto *useKnob = window->findChild<QCheckBox *>();
        QVERIFY(useKnob && useKnob->isChecked());
        auto port = std::make_shared<FakePort>();
        keyer->connectTo(port);
        keyer->onData(port.get(), QByteArray("\x17\x8F", 2));  // connected, knob at 20
        QCOMPARE(keyer->state().wpm, 20);
        useKnob->click();
        QVERIFY(!settings->knobEnabled());
        keyer->onData(port.get(), QByteArray("\x99", 1));
        QCOMPARE(keyer->state().wpm, 20);
        useKnob->click();
        QCOMPARE(keyer->state().wpm, 30);
    }

    void macrosUseTheStationAndName() {
        QPushButton *clear = button("Clear");
        QVERIFY(!clear->isEnabled());

        settings->updateMacro(0, {"HI", "! GM {NAME}"});
        QVERIFY(!macroButton(0)->isEnabled());
        QTest::keyClicks(box("Station"), "k1abc /p!");  // no spaces or punctuation
        QCOMPARE(box("Station")->text(), QString("K1ABC/P"));
        QVERIFY(!macroButton(0)->isEnabled());
        QTest::keyClicks(box("Name"), "Bob");
        QVERIFY(macroButton(0)->isEnabled());
        macroButton(0)->click();
        QCOMPARE(inputText(), QString("K1ABC/P GM Bob"));

        clear->click();
        QVERIFY(box("Station")->text().isEmpty() && box("Name")->text().isEmpty());
        QCOMPARE(inputText(), QString("K1ABC/P GM Bob"));  // left alone
        QVERIFY(!clear->isEnabled() && !macroButton(0)->isEnabled());
    }

    void clearsTheSentText() {
        QPushButton *clear = button("Clear Text");
        QVERIFY(!clear->isEnabled());
        auto port = std::make_shared<FakePort>();
        keyer->connectTo(port);
        keyer->onData(port.get(), QByteArray(1, 23));
        box("Station")->setText("K1ABC");
        keyer->send("CQ TEST");
        keyer->onData(port.get(), "CQ");
        auto *sent = window->findChild<QPlainTextEdit *>();
        QCOMPARE(sent->toPlainText(), QString("CQ"));
        clear->click();
        QVERIFY(sent->toPlainText().isEmpty() && !clear->isEnabled());
        QCOMPARE(box("Station")->text(), QString("K1ABC"));  // left alone
        QVERIFY(keyer->state().queuedCount > 0);                  // and still sending
        keyer->onData(port.get(), " T");
        QCOMPARE(sent->toPlainText().trimmed(), QString("T"));
    }

    void logsContacts() {
        QPushButton *logIt = button("Log");
        QVERIFY(!logIt->isEnabled());
        box("Station")->setText("K1ABC");
        logIt->click();  // no band yet
        QVERIFY(log().isEmpty());
        QCOMPARE(box("Station")->text(), QString("K1ABC"));
        window->findChild<QMessageBox *>()->close();

        settings->setBand("20m");
        QCOMPARE(window->findChild<QComboBox *>()->currentText(), QString("20m"));
        settings->updateMacro(0, {"EXCH", "5NN #{TX}"});
        settings->updateMacro(1, {"TU", "TU{LOG}{TX}"});
        auto port = std::make_shared<FakePort>();
        keyer->connectTo(port);
        keyer->onData(port.get(), QByteArray(1, 23));
        auto use = [&](int index) {
            QTest::qWait(TapGuard::afterStop);
            macroButton(index)->click();
        };
        auto logged = [&](const QString &call) {
            box("Station")->setText(call);
            box("Exchange received")->setText("045");
            logIt->click();
            return log().split('\n').at(log().count('\n') - 1);
        };

        QVERIFY(!logged("K1ABC").contains("<STX"));  // no number was sent
        QCOMPARE(settings->qsoNumber(), 1);
        QVERIFY(box("Station")->text().isEmpty() && box("Exchange received")->text().isEmpty());

        use(0);
        QVERIFY(logged("K2DEF").contains("<STX:1>1 <SRX:2>45 "));
        QCOMPARE(settings->qsoNumber(), 2);
        QVERIFY(!macroButton(1)->isEnabled());  // nobody to log

        use(0);
        box("Station")->setText("K3GHI");
        use(1);  // {LOG} does what the Log button does
        QVERIFY(log().split('\n').at(log().count('\n') - 1).contains("<CALL:5>K3GHI"));
        QVERIFY(log().contains("<STX:1>2 "));
        QCOMPARE(settings->qsoNumber(), 3);
        QVERIFY(box("Station")->text().isEmpty());
        QCOMPARE(log().count("<EOR>"), 3);
    }

    void keepsTheContactIfItCantBeSaved() {
        settings->setBand("20m");
        settings->setLogFolder(folder.filePath("missing"));
        box("Station")->setText("K1ABC");
        button("Log")->click();
        QVERIFY(window->findChild<QMessageBox *>()->text().contains("doesn't exist"));
        QCOMPARE(box("Station")->text(), QString("K1ABC"));
    }

    void countsContestQsos() {
        QSpinBox *number = nullptr;
        for (QSpinBox *box : window->findChildren<QSpinBox *>())
            if (box->accessibleName() == "Next QSO number") number = box;
        QVERIFY(number);
        QCOMPARE(number->text(), QString("001"));
        settings->updateMacro(0, {"EXCH", "5NN #{TX}"});
        settings->updateMacro(1, {"TU", "TU{LOG}{TX}"});

        auto port = std::make_shared<FakePort>();
        keyer->connectTo(port);
        keyer->onData(port.get(), QByteArray(1, 23));
        auto sentBy = [&](int index) {  // and let the keyer finish it
            port->received.clear();
            macroButton(index)->click();
            for (qsizetype i = 0; i < port->received.size(); ++i) {
                const char c = port->received[i];
                keyer->onData(port.get(), QByteArray(1, c));
            }
            return QString::fromLatin1(port->received);
        };
        QCOMPARE(sentBy(0), QString("5NN 001 "));
        settings->setBand("20m");
        box("Station")->setText("K1ABC");
        QCOMPARE(number->text(), QString("001"));  // still the same QSO, so it can be repeated
        QCOMPARE(sentBy(1), QString("TU "));
        QCOMPARE(number->text(), QString("002"));
        macroButton(1)->click();  // a double click counts once
        QCOMPARE(number->text(), QString("002"));
        QCOMPARE(sentBy(0), QString("5NN 002 "));

        number->setFocus();
        number->selectAll();
        QTest::keyClicks(number, "57");
        QCOMPARE(settings->qsoNumber(), 57);
        QCOMPARE(sentBy(0), QString());  // too soon after the last one
        QTest::qWait(TapGuard::afterStop);
        QCOMPARE(sentBy(0), QString("5NN 057 "));
        number->stepDown();
        QCOMPARE(settings->qsoNumber(), 56);
    }

    void helpShowsCutNumbers() {
        QAction *help = nullptr;
        for (QAction *action : window->findChildren<QAction *>())
            if (action->text() == QStringLiteral("&Cut Numbers…")) help = action;
        QVERIFY(help);
        help->trigger();
        auto *shown = window->findChild<QMessageBox *>();
        QVERIFY(shown->isVisible() && !shown->isModal());
        QCOMPARE(shown->text().count("<tr>"), 11);
        QCOMPARE(shown->text().count("<img"), 18);  // 10 digits and 8 cut letters
    }

    void aboutShowsTheVersion() {
        QAction *about = nullptr;
        for (QAction *action : window->findChildren<QAction *>())
            if (action->text() == QStringLiteral("&About…")) about = action;
        QVERIFY(about && about->menuRole() == QAction::NoRole);
        about->trigger();
        about->trigger();
        const QList<QMessageBox *> boxes = window->findChildren<QMessageBox *>();
        QCOMPARE(boxes.size(), 1);
        QVERIFY(boxes.first()->isVisible() && !boxes.first()->isModal());
        QVERIFY(boxes.first()->text().contains(QStringLiteral("Version " MORIARTY_VERSION)));
        QVERIFY(boxes.first()->text().contains("not connected"));
        QVERIFY(boxes.first()->text().contains(QStringLiteral("© 2026 Mike Case")));
    }

    void rightClickDoesNotUseTheMacro() {
        settings->updateMacro(6, {"HI", "HI OM"});
        rightClick(macroButton(6));
        QVERIFY(inputText().isEmpty());
    }
};

QTEST_MAIN(MainWindowTest)
#include "MainWindowTest.moc"
