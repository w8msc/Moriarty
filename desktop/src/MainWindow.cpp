#include "MainWindow.h"

#include "AppSettings.h"
#include "SendButton.h"
#include "SettingsDialog.h"

#include <QAccessible>
#include <QApplication>
#include <QButtonGroup>
#include <QEvent>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSpinBox>
#include <QStyle>
#include <QStyleHints>
#include <QSysInfo>
#include <QVBoxLayout>

namespace {

bool blank(const QString &text) { return text.trimmed().isEmpty(); }

/// The next QSO number, shown as it's sent.
class QsoNumberBox : public QSpinBox {
protected:
    QString textFromValue(int value) const override { return qsoNumberText(value); }
    // Scrolling past it must not change the number.
    void wheelEvent(QWheelEvent *event) override { event->ignore(); }
};

QPalette darkPalette() {
    QPalette palette;
    const QColor window(45, 45, 48), base(30, 30, 32), text(230, 230, 230), dim(130, 130, 130);
    palette.setColor(QPalette::Window, window);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, window);
    palette.setColor(QPalette::ToolTipBase, base);
    palette.setColor(QPalette::ToolTipText, text);
    palette.setColor(QPalette::PlaceholderText, dim);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::Button, QColor(60, 60, 64));
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::BrightText, Qt::red);
    palette.setColor(QPalette::Light, QColor(80, 80, 84));
    palette.setColor(QPalette::Midlight, QColor(70, 70, 74));
    palette.setColor(QPalette::Mid, QColor(50, 50, 54));
    palette.setColor(QPalette::Dark, QColor(25, 25, 27));
    palette.setColor(QPalette::Shadow, Qt::black);
    palette.setColor(QPalette::Highlight, QColor(42, 130, 218));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Link, QColor(80, 160, 240));
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        palette.setColor(QPalette::Disabled, role, dim);
    return palette;
}

/// Sets the colors of every window. Where the platform can't switch them itself (some Linux
/// desktops), the Fusion style is used with colors set here.
void applyAppearance(Appearance appearance) {
    static bool overridden = false;
    const Qt::ColorScheme wanted = appearance == Appearance::Light ? Qt::ColorScheme::Light
                                   : appearance == Appearance::Dark ? Qt::ColorScheme::Dark
                                                                    : Qt::ColorScheme::Unknown;
    QStyleHints *hints = QGuiApplication::styleHints();
    hints->setColorScheme(wanted);
    if (wanted == Qt::ColorScheme::Unknown || hints->colorScheme() == wanted) {
        if (overridden) QApplication::setPalette(QApplication::style()->standardPalette());
        overridden = false;
        return;
    }
    if (!overridden) QApplication::setStyle(QStringLiteral("Fusion"));
    overridden = true;
    QApplication::setPalette(wanted == Qt::ColorScheme::Dark ? darkPalette()
                                                             : QApplication::style()->standardPalette());
}

}  // namespace

MainWindow::MainWindow(AppSettings &settings, WinKeyer &keyer, QWidget *parent)
    : QMainWindow(parent), settings(settings), keyer(keyer) {
    clock.start();
    setWindowTitle(QStringLiteral("Moriarty"));
    buildMenus();
    setCentralWidget(buildContent());
    setMinimumSize(620, 400);
    resize(680, 460);

    QObject::connect(&keyer, &WinKeyer::stateChanged, this, &MainWindow::showState);
    QObject::connect(&settings, &AppSettings::changed, this, &MainWindow::showMacros);
    auto setUpKnob = [&settings, &keyer] {
        keyer.setKnobInterval(settings.knobInterval());
        keyer.setKnobRange(settings.knobLowest(), settings.knobHighest());
    };
    QObject::connect(&settings, &AppSettings::changed, this, setUpKnob);
    setUpKnob();
    showMacros();
    showState();
}

void MainWindow::buildMenus() {
    QMenu *file = menuBar()->addMenu(QStringLiteral("&File"));
    connectAction = file->addAction(QStringLiteral("&Connect"), this, &MainWindow::connectOrDisconnect);
    connectAction->setShortcut(Qt::CTRL | Qt::Key_K);
    file->addSeparator();
    QAction *settingsAction = file->addAction(QStringLiteral("&Settings…"), this, &MainWindow::showSettings);
    settingsAction->setShortcut(QKeySequence::Preferences);
    if (settingsAction->shortcut().isEmpty()) settingsAction->setShortcut(Qt::CTRL | Qt::Key_Comma);
    settingsAction->setMenuRole(QAction::PreferencesRole);  // the app menu, on a Mac
    file->addSeparator();
    QAction *exit = file->addAction(QStringLiteral("E&xit"), qApp, &QApplication::quit);
    exit->setShortcut(QKeySequence::Quit);
    if (exit->shortcut().isEmpty()) exit->setShortcut(Qt::CTRL | Qt::Key_Q);
    exit->setMenuRole(QAction::QuitRole);

    QMenu *help = menuBar()->addMenu(QStringLiteral("&Help"));
    QAction *about = help->addAction(QStringLiteral("&About…"), this, &MainWindow::showAbout);
    about->setMenuRole(QAction::NoRole);  // stay here on a Mac too
#ifdef Q_OS_MACOS
    // The usual place on a Mac: Qt moves this one to the app menu.
    help->addAction(QStringLiteral("About Moriarty"), this, &MainWindow::showAbout)->setMenuRole(QAction::AboutRole);
#endif
}

QWidget *MainWindow::buildContent() {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setSpacing(12);

    // Connection
    auto *top = new QHBoxLayout;
    statusDot = new QLabel;
    statusDot->setFixedSize(10, 10);
    statusText = new QLabel;
    connectButton = new QPushButton;
    connectButton->setToolTip(QStringLiteral("Ctrl+K"));
    QObject::connect(connectButton, &QPushButton::clicked, this, &MainWindow::connectOrDisconnect);
    top->addWidget(statusDot);
    top->addWidget(statusText);
    top->addStretch();
    top->addWidget(connectButton);
    layout->addLayout(top);

    // Speed and radio
    auto *controls = new QHBoxLayout;
    speed = new QSpinBox;
    speed->setRange(5, 60);
    speed->setSuffix(QStringLiteral(" WPM"));
    speed->setValue(keyer.state().wpm);
    speed->setToolTip(QStringLiteral("Speed. Alt+Up and Alt+Down also change it."));
    speed->setAccessibleName(QStringLiteral("Speed"));
    QObject::connect(speed, &QSpinBox::valueChanged, &keyer, &WinKeyer::setWpm);
    controls->addWidget(speed);
    controls->addSpacing(20);
    auto *radioLabel = new QLabel(QStringLiteral("Radio"));
    controls->addWidget(radioLabel);
    radio = new QButtonGroup(this);
    for (int number : {1, 2}) {
        auto *button = new QPushButton(QString::number(number));
        button->setCheckable(true);
        button->setFixedWidth(48);
        button->setAccessibleName(QStringLiteral("Radio %1").arg(number));
        radio->addButton(button, number);
        controls->addWidget(button);
        needsConnection << button;
    }
    radio->button(1)->setChecked(true);
    QObject::connect(radio, &QButtonGroup::idClicked, &keyer, &WinKeyer::setRadio);
    controls->addStretch();
    controls->addWidget(new QLabel(QStringLiteral("Next QSO")));
    qsoNumber = new QsoNumberBox;
    qsoNumber->setRange(1, AppSettings::maxQsoNumber);
    qsoNumber->setAccessibleName(QStringLiteral("Next QSO number"));
    qsoNumber->setToolTip(QStringLiteral("The number a macro sends for #.\n"
                                         "A macro with <NEXT> adds 1. Type a number to change it."));
    QObject::connect(qsoNumber, &QSpinBox::valueChanged, &settings, &AppSettings::setQsoNumber);
    controls->addWidget(qsoNumber);
    layout->addLayout(controls);
    needsConnection << speed << radioLabel;

    // Sent text
    sent = new QPlainTextEdit;
    sent->setReadOnly(true);
    sent->setPlaceholderText(QStringLiteral("Sent CW appears here."));
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    QFont big = mono;
    big.setPointSize(20);
    sent->setFont(big);
    sent->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(sent, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) {
        QMenu menu;
        menu.addAction(QStringLiteral("Copy"), sent, &QPlainTextEdit::copy);
        menu.addAction(QStringLiteral("Clear"), &keyer, &WinKeyer::clearSentText);
        menu.exec(sent->mapToGlobal(at));
    });
    layout->addWidget(sent, 1);

    // Macros: two rows of five on F1-F10. Bold ones transmit at once; the others fill the box.
    auto *grid = new QGridLayout;
    grid->setSpacing(8);
    for (int i = 0; i < 10; ++i) {
        auto *button = new QPushButton;
        button->setFocusPolicy(Qt::NoFocus);  // keep typing in the text box
        QObject::connect(button, &QPushButton::clicked, this, [this, i] { useMacro(i); });
        // Right-clicks. A filter sees them on disabled buttons too, such as empty macros.
        button->installEventFilter(this);
        grid->addWidget(button, i / 5, i % 5);
        macroButtons << button;
    }
    layout->addLayout(grid);

    // Input
    auto *bottom = new QHBoxLayout;
    input = new QLineEdit;
    input->setPlaceholderText(QStringLiteral("Type text to send and press Return"));
    input->setFont(mono);
    QObject::connect(input, &QLineEdit::returnPressed, this, [this] { submit(input->text()); });
    QObject::connect(input, &QLineEdit::textChanged, this, &MainWindow::showState);
    sendButton = new SendButton;
    QObject::connect(sendButton, &QPushButton::clicked, this, &MainWindow::sendClicked);
    bottom->addWidget(input, 1);
    bottom->addWidget(sendButton);
    layout->addLayout(bottom);

    dropped = new QLabel;
    dropped->setStyleSheet(QStringLiteral("color: #d03030"));
    dropped->setWordWrap(true);
    dropped->hide();
    layout->addWidget(dropped);

    // Shortcuts
    auto *faster = new QShortcut(Qt::ALT | Qt::Key_Up, this);
    QObject::connect(faster, &QShortcut::activated, this, [this] {
        if (keyer.state().isConnected) speed->stepUp();
    });
    auto *slower = new QShortcut(Qt::ALT | Qt::Key_Down, this);
    QObject::connect(slower, &QShortcut::activated, this, [this] {
        if (keyer.state().isConnected) speed->stepDown();
    });
    auto *stop = new QShortcut(Qt::Key_Escape, this);
    QObject::connect(stop, &QShortcut::activated, &keyer, &WinKeyer::abort);

    return page;
}

void MainWindow::connectOrDisconnect() {
    const KeyerState &state = keyer.state();
    if (state.isConnected || state.isConnecting) keyer.disconnect();
    else connectKeyer();
}

/// Connects to the port chosen in Settings, or the first one if none has been.
void MainWindow::connectKeyer() {
    const QList<SerialPort::Info> found = SerialPort::availablePorts();
    QString path = settings.port();
    if (path.isEmpty() && !found.isEmpty()) path = found.first().path;
    const bool present = std::any_of(found.begin(), found.end(),
                                     [&](const SerialPort::Info &info) { return info.path == path; });
    if (!present) {
        keyer.fail(settings.port().isEmpty()
                       ? QStringLiteral("No keyer found. Check the USB cable.")
                       : QStringLiteral("The keyer chosen in Settings isn't connected. Plug it in, or choose another."));
        return;
    }
    settings.setPort(path);
    QString error;
    std::shared_ptr<SerialPort> port = SerialPort::open(path, settings.twoStopBits(), &error);
    if (!port) return keyer.fail(error);
    const SerialPort *raw = port.get();
    QObject::connect(raw, &SerialPort::dataReceived, &keyer,
                     [this, raw](const QByteArray &bytes) { keyer.onData(raw, bytes); });
    QObject::connect(raw, &SerialPort::lost, &keyer, [this, raw] { keyer.onPortLost(raw); });
    keyer.connectTo(port);
}

void MainWindow::showState() {
    const KeyerState &state = keyer.state();
    guard.update(state.isSending, now());

    QString text = QStringLiteral("Not connected");
    QString color = QStringLiteral("gray");
    if (state.isConnecting) {
        text = QStringLiteral("Connecting…");
        color = QStringLiteral("#e0b000");
    } else if (state.isConnected) {
        text = state.firmwareVersion
                   ? QStringLiteral("WinKeyer %1.%2").arg(*state.firmwareVersion / 10).arg(*state.firmwareVersion % 10)
                   : QStringLiteral("WinKeyer");
        if (state.isBusy) text += QStringLiteral(", sending");
        color = state.isBusy ? QStringLiteral("orange") : QStringLiteral("#30b030");
    }
    statusText->setText(text);
    statusDot->setStyleSheet(QStringLiteral("background: %1; border-radius: 5px").arg(color));

    const QString action = state.isConnected || state.isConnecting ? QStringLiteral("Disconnect")
                                                                    : QStringLiteral("Connect");
    connectButton->setText(action);
    connectAction->setText(action);
    for (QWidget *widget : needsConnection) widget->setEnabled(state.isConnected);
    if (speed->value() != state.wpm) {
        const QSignalBlocker quiet(speed);
        speed->setValue(state.wpm);
    }
    radio->button(state.radio)->setChecked(true);

    if (sent->toPlainText() != state.sentText) {
        sent->setPlainText(state.sentText);
        sent->verticalScrollBar()->setValue(sent->verticalScrollBar()->maximum());
    }

    const bool canSend = state.isConnected && !blank(input->text());
    sendButton->display(state.isSending, state.progress, state.queuedCount);
    sendButton->setEnabled(state.isSending || canSend);

    const QString droppedText = QStringLiteral("Not sent (no Morse equivalent): ") + state.droppedText;
    if (state.droppedText.isEmpty()) {
        dropped->hide();
    } else if (dropped->isHidden() || dropped->text() != droppedText) {
        dropped->setText(droppedText);
        dropped->show();
        QAccessibleAnnouncementEvent event(dropped, QStringLiteral("Not sent: ") + state.droppedText);
        QAccessible::updateAccessibility(&event);
    }

    if (state.isConnected && !wasConnected) input->setFocus();
    wasConnected = state.isConnected;

    for (QPushButton *button : macroButtons) {
        const int index = int(macroButtons.indexOf(button));
        const Macro &macro = settings.macros()[index];
        const bool ready = !macro.isEmpty() && !macro.missing(settings.myCall(), settings.grid());
        button->setEnabled(ready && (!macro.sends() || state.isConnected));
    }

    if (state.error && !errorBox) {
        errorBox = new QMessageBox(QMessageBox::Warning, QStringLiteral("Keyer problem"), *state.error,
                                   QMessageBox::Ok, this);
        errorBox->setAttribute(Qt::WA_DeleteOnClose);
        QObject::connect(errorBox, &QMessageBox::finished, &keyer, &WinKeyer::dismissError);
        errorBox->open();
    }
}

void MainWindow::showMacros() {
    // Only when it differs, so as not to disturb a number being typed.
    if (qsoNumber->value() != settings.qsoNumber()) qsoNumber->setValue(settings.qsoNumber());
    const QList<Macro> &macros = settings.macros();
    for (int i = 0; i < macroButtons.size(); ++i) {
        QPushButton *button = macroButtons[i];
        const Macro &macro = macros[i];
        button->setText(macro.isEmpty() ? QString() : macro.label);
        button->setShortcut(QKeySequence(Qt::Key_F1 + i));  // setText clears it
        QFont font = button->font();
        font.setBold(macro.sends());
        button->setFont(font);
        button->setToolTip(QStringLiteral("F%1").arg(i + 1) + (macro.isEmpty() ? QString() : ": " + macro.message) +
                           QStringLiteral("\nRight-click to edit"));
        button->setAccessibleName(macro.isEmpty() ? QStringLiteral("Macro %1, empty").arg(i + 1) : macro.label);
    }
    showState();

    applyAppearance(settings.appearance());
    // Make the chosen radio stand out in every style and color scheme. Set again on each change,
    // because a style sheet keeps the colors it was given.
    for (QAbstractButton *button : radio->buttons()) {
        const QPalette colors = QApplication::palette();
        button->setStyleSheet(
            QStringLiteral("QPushButton { padding: 4px; border: 1px solid %1; border-radius: 5px;"
                           " background: %2; color: %3; }"
                           "QPushButton:disabled { color: %4; }"
                           "QPushButton:checked { background: %5; color: %6; }")
                .arg(colors.color(QPalette::Mid).name(), colors.color(QPalette::Button).name(),
                     colors.color(QPalette::ButtonText).name(),
                     colors.color(QPalette::Disabled, QPalette::ButtonText).name(),
                     colors.color(QPalette::Highlight).name(), colors.color(QPalette::HighlightedText).name()));
    }
}

void MainWindow::useMacro(int index) {
    const Macro &macro = settings.macros()[index];
    if (macro.isEmpty() || macro.missing(settings.myCall(), settings.grid())) return;
    const QString text = joinText(input->text(), macro.expand(settings.myCall(), settings.grid(), settings.qsoNumber()));
    if (!macro.sends()) {
        input->setText(text);
        input->setFocus();
    } else if (guard.macro(index, now())) {
        const bool finishesQso = macro.countsQso();
        if (submit(text) && finishesQso) settings.setQsoNumber(settings.qsoNumber() + 1);
    }
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() == QEvent::ContextMenu) {
        const qsizetype index = macroButtons.indexOf(watched);
        if (index >= 0) {
            editMacro(int(index));
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

/// Not modal, so that Stop can still be used while editing.
void MainWindow::editMacro(int index) {
    QPointer<MacroEditor> &editor = macroEditors[size_t(index)];
    if (!editor) {
        editor = new MacroEditor(settings, index, this);
        editor->setAttribute(Qt::WA_DeleteOnClose);
    }
    editor->show();
    editor->raise();
    editor->activateWindow();
}

void MainWindow::sendClicked() {
    switch (guard.tap(now())) {
    case TapGuard::Action::Send: submit(input->text()); break;
    case TapGuard::Action::Stop: keyer.abort(); break;
    case TapGuard::Action::Ignore: break;
    }
}

bool MainWindow::submit(const QString &text) {
    if (!keyer.state().isConnected || blank(text)) return false;
    keyer.send(text + ' ');
    input->clear();
    return keyer.state().isConnected;  // false if the keyer was lost
}

void MainWindow::showSettings() {
    if (!settingsDialog) settingsDialog = new SettingsDialog(settings, keyer, this);
    settingsDialog->show();
    settingsDialog->raise();
    settingsDialog->activateWindow();
}

/// Not modal, so that Stop can still be used while it's open.
void MainWindow::showAbout() {
    if (!aboutBox) {
        const std::optional<int> firmware = keyer.state().firmwareVersion;
        const QString connected =
            keyer.state().isConnected && firmware
                ? QStringLiteral("WinKeyer %1.%2").arg(*firmware / 10).arg(*firmware % 10)
                : QStringLiteral("not connected");
        aboutBox = new QMessageBox(this);
        aboutBox->setAttribute(Qt::WA_DeleteOnClose);
        aboutBox->setModal(false);
        aboutBox->setWindowTitle(QStringLiteral("About Moriarty"));
        aboutBox->setIconPixmap(QApplication::windowIcon().pixmap(64));
        aboutBox->setTextFormat(Qt::RichText);
        aboutBox->setText(
            QStringLiteral("<h3>Moriarty</h3><p>Version %1</p>"
                           "<p>Sends typed text and macros as Morse code through a K1EL WinKeyer or a "
                           "compatible keyer, such as K3NG or the Mortty.</p>"
                           "<p>Keyer: %2<br>System: %3<br>Built with Qt %4 (LGPL)</p>")
                .arg(QStringLiteral(MORIARTY_VERSION), connected, QSysInfo::prettyProductName().toHtmlEscaped(),
                     QString::fromLatin1(qVersion())));
        aboutBox->setStandardButtons(QMessageBox::Ok);
    }
    aboutBox->show();
    aboutBox->raise();
    aboutBox->activateWindow();
}
