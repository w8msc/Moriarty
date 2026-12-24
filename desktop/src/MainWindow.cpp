#include "MainWindow.h"

#include "Adif.h"
#include "AppSettings.h"
#include "SendButton.h"
#include "SettingsDialog.h"
#include "StatusLight.h"

#include <QAccessible>
#include <QApplication>
#include <QBuffer>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QScrollBar>
#include <QShortcut>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyle>
#include <QStyleHints>
#include <QSysInfo>
#include <QVBoxLayout>

namespace {

bool blank(const QString &text) { return text.trimmed().isEmpty(); }

/// Dots and dashes as a picture for rich text, since in most fonts they're tiny. A dash is as
/// long as three dots, with a gap of one between them.
QString morseImage(const QString &morse, const QColor &color) {
    if (morse.isEmpty()) return {};
    constexpr int unit = 9, sharpness = 3;  // drawn larger for high-resolution screens
    int width = -unit;
    for (QChar mark : morse) width += (mark == '.' ? 1 : 3) * unit + unit;
    QImage image(width * sharpness, unit * sharpness, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(sharpness, sharpness);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    int x = 0;
    for (QChar mark : morse) {
        const int length = (mark == '.' ? 1 : 3) * unit;
        painter.drawRoundedRect(QRectF(x, 0, length, unit), unit / 2.0, unit / 2.0);
        x += length + unit;
    }
    painter.end();
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return QStringLiteral("<img src='data:image/png;base64,%1' width='%2' height='%3'>")
        .arg(QString::fromLatin1(png.toBase64())).arg(width).arg(unit);
}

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
    statusBar()->setSizeGripEnabled(false);
    setMinimumSize(640, 480);
    resize(720, 540);

    QObject::connect(&keyer, &WinKeyer::stateChanged, this, &MainWindow::showState);
    QObject::connect(&settings, &AppSettings::changed, this, &MainWindow::showMacros);
    auto setUpKnob = [&settings, &keyer] {
        keyer.setKnobInterval(settings.knobInterval());
        keyer.setKnobRange(settings.knobLowest(), settings.knobHighest());
        keyer.setKnobEnabled(settings.knobEnabled());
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
    help->addAction(QStringLiteral("&Cut Numbers…"), this, &MainWindow::showCutNumbers)->setMenuRole(QAction::NoRole);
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
    top->addSpacing(16);
    sendingLight = new StatusLight(QStringLiteral("Sending"), QColor(0xff, 0x95, 0x00),
                                   QStringLiteral("The keyer is sending Morse code"));
    paddleLight = new StatusLight(QStringLiteral("Paddle"), QColor(0x2f, 0x80, 0xed),
                                  QStringLiteral("The paddle was used. This stops any text being sent."));
    waitingLight = new StatusLight(QStringLiteral("Text waiting"), QColor(0xe0, 0xb0, 0x00),
                                   QStringLiteral("There is text that hasn't been keyed yet"));
    for (StatusLight *light : {sendingLight, paddleLight, waitingLight}) {
        top->addWidget(light);
        top->addSpacing(6);
        needsConnection << light;
    }
    // Paddle reports can be over in an instant, so keep the light on long enough to see.
    paddleHold.setSingleShot(true);
    paddleHold.setInterval(600);
    QObject::connect(&paddleHold, &QTimer::timeout, this, &MainWindow::showState);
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
    useKnob = new QCheckBox(QStringLiteral("Use knob"));
    useKnob->setToolTip(QStringLiteral("Let the knob on the keyer set the speed"));
    useKnob->setFocusPolicy(Qt::NoFocus);  // keep typing in the text box
    useKnob->setChecked(settings.knobEnabled());
    QObject::connect(useKnob, &QCheckBox::toggled, &settings, &AppSettings::setKnobEnabled);
    controls->addWidget(useKnob);
    knobText = new QLabel;
    knobText->setToolTip(QStringLiteral("The speed the knob is set to"));
    knobText->setMinimumWidth(knobText->fontMetrics().horizontalAdvance(QStringLiteral("(40)")) + 4);
    controls->addWidget(knobText);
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
    clearText = new QPushButton(QStringLiteral("Clear Text"));
    clearText->setToolTip(QStringLiteral("Empty the box of sent text"));
    clearText->setFocusPolicy(Qt::NoFocus);
    QObject::connect(clearText, &QPushButton::clicked, &keyer, &WinKeyer::clearSentText);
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

    // The other station
    auto *contact = new QHBoxLayout;
    station = new QLineEdit;
    station->setAccessibleName(QStringLiteral("Station"));
    station->setToolTip(QStringLiteral("The other station's call. Macros send it for <STA>."));
    station->setMaxLength(20);
    station->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[A-Za-z0-9/]*")), station));
    name = new QLineEdit;
    name->setAccessibleName(QStringLiteral("Name"));
    name->setToolTip(QStringLiteral("The operator's name. Macros send it for <NAM>."));
    name->setMaxLength(30);
    clearContact = new QPushButton(QStringLiteral("Clear"));
    clearContact->setToolTip(QStringLiteral("Empty these boxes for the next station"));
    clearContact->setFocusPolicy(Qt::NoFocus);
    QObject::connect(station, &QLineEdit::textEdited, this, [this](const QString &text) {
        const int cursor = station->cursorPosition();
        station->setText(text.toUpper());
        station->setCursorPosition(cursor);
    });
    for (QLineEdit *box : {station, name}) {
        box->setFixedWidth(90);
        QObject::connect(box, &QLineEdit::textChanged, this, &MainWindow::showState);
    }
    QObject::connect(station, &QLineEdit::returnPressed, this, [this] { name->setFocus(); });
    QObject::connect(name, &QLineEdit::returnPressed, this, [this] { input->setFocus(); });
    QObject::connect(clearContact, &QPushButton::clicked, this, &MainWindow::clearQso);
    contact->addWidget(new QLabel(QStringLiteral("Station")));
    contact->addWidget(station);
    contact->addSpacing(8);
    contact->addWidget(new QLabel(QStringLiteral("Name")));
    contact->addWidget(name);
    contact->addWidget(clearContact);
    contact->addStretch();
    contact->addWidget(clearText);
    layout->addLayout(contact);

    // The rest of what's logged
    auto *details = new QHBoxLayout;
    auto addBox = [&](const QString &label, const QString &accessibleName, int width, const QString &text) {
        auto *box = new QLineEdit(text);  // before connecting: the window isn't finished
        box->setAccessibleName(accessibleName);
        if (width) box->setFixedWidth(width);
        details->addWidget(new QLabel(label));
        details->addWidget(box, width ? 0 : 1);
        QObject::connect(box, &QLineEdit::textChanged, this, &MainWindow::showState);
        return box;
    };
    band = new QComboBox;
    band->setAccessibleName(QStringLiteral("Band"));
    band->addItem(QStringLiteral("Choose"), QString());
    for (const QString &each : adifBands()) band->addItem(each, each);
    band->setCurrentIndex(std::max(0, band->findData(settings.band())));
    QObject::connect(band, &QComboBox::activated, this,
                     [this](int row) { settings.setBand(band->itemData(row).toString()); });
    details->addWidget(new QLabel(QStringLiteral("Band")));
    details->addWidget(band);
    rstSent = addBox(QStringLiteral("RST sent"), QStringLiteral("RST sent"), 48, QStringLiteral("599"));
    rstReceived = addBox(QStringLiteral("Rcvd"), QStringLiteral("RST received"), 48, QStringLiteral("599"));
    exchange = addBox(QStringLiteral("Exch rcvd"), QStringLiteral("Exchange received"), 0, QString());
    exchange->setToolTip(QStringLiteral("The number or other exchange they sent"));
    for (QLineEdit *box : {rstSent, rstReceived}) {
        box->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[1-9]{0,3}")), box));
    }
    logButton = new QPushButton(QStringLiteral("Log"));
    logButton->setShortcut(Qt::CTRL | Qt::Key_L);
    logButton->setFocusPolicy(Qt::NoFocus);
    QObject::connect(logButton, &QPushButton::clicked, this, &MainWindow::logQso);
    QObject::connect(exchange, &QLineEdit::returnPressed, this, [this] { input->setFocus(); });
    details->addWidget(logButton);
    layout->addLayout(details);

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
        color = QStringLiteral("#30b030");
    }
    statusText->setText(text);
    sendingLight->set(state.isBusy);
    if (state.isPaddling) paddleHold.start();
    if (!state.isConnected) paddleHold.stop();
    paddleLight->set(state.isPaddling || paddleHold.isActive());
    waitingLight->set(state.queuedCount > 0);
    knobText->setText(state.knobWpm ? QStringLiteral("(%1)").arg(*state.knobWpm) : QString());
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

    clearText->setEnabled(!state.sentText.isEmpty());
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

    const auto standard = QStringLiteral("599");
    clearContact->setEnabled(!station->text().isEmpty() || !name->text().isEmpty() || !exchange->text().isEmpty() ||
                             rstSent->text() != standard || rstReceived->text() != standard);
    logButton->setEnabled(!station->text().isEmpty());
    logButton->setToolTip(QStringLiteral("Save this contact in %1").arg(settings.logPath()));

    if (state.isConnected && !wasConnected) input->setFocus();
    wasConnected = state.isConnected;

    for (QPushButton *button : macroButtons) {
        const int index = int(macroButtons.indexOf(button));
        const Macro &macro = settings.macros()[index];
        const bool ready = !macro.isEmpty() && !macro.missing(macroValues());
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

void MainWindow::clearQso() {
    for (QLineEdit *box : {station, name, exchange}) box->clear();
    for (QLineEdit *box : {rstSent, rstReceived}) box->setText(QStringLiteral("599"));
    numberSent.reset();
    station->setFocus();
}

void MainWindow::logQso() {
    if (station->text().isEmpty()) return;
    if (settings.band().isEmpty()) {
        band->setFocus();
        return showProblem(QStringLiteral("Not logged"), QStringLiteral("Choose the band first."));
    }
    const Qso qso{.station = station->text(),
                  .name = name->text(),
                  .time = QDateTime::currentDateTimeUtc(),
                  .band = settings.band(),
                  .rstSent = rstSent->text(),
                  .rstReceived = rstReceived->text(),
                  .numberSent = numberSent,
                  .exchangeReceived = exchange->text(),
                  .myCall = settings.myCall(),
                  .myGrid = settings.grid()};
    if (const auto problem = appendToLog(settings.logPath(), qso))
        return showProblem(QStringLiteral("Not logged"), *problem);
    statusBar()->showMessage(QStringLiteral("Logged %1 on %2 at %3 UTC")
                                 .arg(qso.station, qso.band, qso.time.toString(QStringLiteral("HH:mm"))), 8000);
    // A macro with <NEXT> may have moved on already.
    if (numberSent == settings.qsoNumber()) {
        settings.setQsoNumber(settings.qsoNumber() + 1);
        countedByLog = true;
    }
    clearQso();
}

void MainWindow::showProblem(const QString &title, const QString &text) {
    auto *box = new QMessageBox(QMessageBox::Warning, title, text, QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}

void MainWindow::showMacros() {
    band->setCurrentIndex(std::max(0, band->findData(settings.band())));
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

MacroValues MainWindow::macroValues() const {
    MacroValues values = settings.macroValues();
    values.station = station->text().trimmed();
    values.name = name->text().trimmed();
    return values;
}

void MainWindow::useMacro(int index) {
    const Macro &macro = settings.macros()[index];
    if (macro.isEmpty() || macro.missing(macroValues())) return;
    const QString text = joinText(input->text(), macro.expand(macroValues()));
    const std::optional<int> number =
        macro.message.contains(Macro::number) ? std::optional(settings.qsoNumber()) : std::nullopt;
    if (!macro.sends()) {
        if (number) numberSent = number;
        input->setText(text);
        input->setFocus();
    } else if (guard.macro(index, now())) {
        const bool finishesQso = macro.countsQso();
        if (!submit(text)) return;
        if (number) {
            numberSent = number;
            countedByLog = false;
        }
        if (finishesQso && !countedByLog) settings.setQsoNumber(settings.qsoNumber() + 1);
        if (finishesQso) countedByLog = false;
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

/// Not modal, so it can stay open while operating.
void MainWindow::showCutNumbers() {
    if (!cutNumbersBox) {
        struct Digit {
            const char *digit, *morse, *cut, *cutMorse;
        };
        static constexpr Digit digits[] = {
            {"1", ".----", "A", ".-"},   {"2", "..---", "U", "..-"}, {"3", "...--", "V", "...-"},
            {"4", "....-", "", ""},      {"5", ".....", "E", "."},   {"6", "-....", "", ""},
            {"7", "--...", "B", "-..."}, {"8", "---..", "D", "-.."}, {"9", "----.", "N", "-."},
            {"0", "-----", "T", "-"},
        };
        auto code = [this](const char *morse) {
            return morseImage(QString::fromLatin1(morse), palette().color(QPalette::WindowText));
        };
        QString rows;
        for (const Digit &each : digits) {
            const QString cut = QString::fromUtf8(each.cut);
            rows += QStringLiteral("<tr><td align='center' valign='middle' class='big'>%1</td><td valign='middle'>%2</td>"
                                   "<td align='center' valign='middle' class='big'>%3</td><td valign='middle'>%4</td></tr>")
                        .arg(QString::fromUtf8(each.digit), code(each.morse),
                             cut.isEmpty() ? QStringLiteral("none") : cut, code(each.cutMorse));
        }
        cutNumbersBox = new QMessageBox(this);
        cutNumbersBox->setAttribute(Qt::WA_DeleteOnClose);
        cutNumbersBox->setModal(false);
        cutNumbersBox->setWindowTitle(QStringLiteral("Cut Numbers"));
        cutNumbersBox->setTextFormat(Qt::RichText);
        cutNumbersBox->setText(
            QStringLiteral("<style>.big { font-size: 18pt; font-weight: bold; }"
                           "p, th { font-size: 14pt; }</style>"
                           "<h1>Cut numbers</h1>"
                           "<p style='font-weight:normal'>Short letters sent in place of long digits.</p>"
                           "<table cellpadding='6' style='font-weight:normal'>"
                           "<tr><th>Digit</th><th>Morse</th><th>Cut</th><th>Morse</th></tr>%1</table>"
                           "<p style='font-weight:normal'><b>T</b> and <b>N</b> are the most common, then <b>A</b>. "
                           "The rest are rarer.</p>"
                           "<p style='font-weight:normal'>5NN = 599 &nbsp; TT1 = 001 &nbsp; 1T = 10 &nbsp; "
                           "NA = 91</p>"
                           "<p style='font-weight:normal'>Type the letters in a macro to send them, as in 5NN. "
                           "# always sends full digits.</p>")
                .arg(rows));
        cutNumbersBox->setStandardButtons(QMessageBox::Close);
    }
    cutNumbersBox->show();
    cutNumbersBox->raise();
    cutNumbersBox->activateWindow();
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
