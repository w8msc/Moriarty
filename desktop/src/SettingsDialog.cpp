#include "SettingsDialog.h"

#include "AppSettings.h"
#include "SerialPort.h"
#include "WinKeyer.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStyle>
#include <QTabWidget>
#include <QTextDocument>
#include <QVBoxLayout>
#include <algorithm>

namespace {

QLabel *problemLabel(const QString &text) {
    auto *label = new QLabel(text);
    label->setStyleSheet(QStringLiteral("color: #d03030"));
    label->setWordWrap(true);
    label->hide();
    return label;
}

/// Radio buttons, one per choice, with the button's id as the value.
QButtonGroup *choices(QBoxLayout *layout, const QList<std::pair<int, QString>> &options) {
    auto *group = new QButtonGroup(layout);
    for (const auto &[id, text] : options) {
        auto *button = new QRadioButton(text);
        group->addButton(button, id);
        layout->addWidget(button);
    }
    return group;
}

/// What a macro would send, with stand-ins for the station and name in the main window.
MacroValues previewValues(const AppSettings &settings) {
    MacroValues values = settings.macroValues();
    values.station = QStringLiteral("[station]");
    values.name = QStringLiteral("[name]");
    return values;
}

/// A macro's message: one line of text, wrapped to show 3 rows of 100 characters.
class MessageBox : public QPlainTextEdit {
public:
    explicit MessageBox(const QString &text) : QPlainTextEdit(text) {
        setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        setTabChangesFocus(true);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);  // it wraps; the bar would hide a row
        const QFontMetrics metrics(font());
        const int margins = 2 * (frameWidth() + int(document()->documentMargin()));
        const int scrollBar = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
        setMinimumWidth(metrics.horizontalAdvance(QString(100, 'M')) + margins + scrollBar + 2);
        setFixedHeight(3 * metrics.lineSpacing() + margins + 2);
    }

protected:
    void keyPressEvent(QKeyEvent *event) override {
        // Left to the dialog, where it saves.
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) event->ignore();
        else QPlainTextEdit::keyPressEvent(event);
    }
    void insertFromMimeData(const QMimeData *source) override {
        insertPlainText(source->text().simplified());
    }
};

}  // namespace

SettingsDialog::SettingsDialog(AppSettings &settings, WinKeyer &keyer, QWidget *parent)
    : QDialog(parent), settings(settings), keyer(keyer) {
    setWindowTitle(QStringLiteral("Settings"));
    auto *tabs = new QTabWidget;
    tabs->addTab(generalTab(), QStringLiteral("General"));
    tabs->addTab(macrosTab(), QStringLiteral("Macros"));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    QObject::connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(tabs);
    layout->addWidget(buttons);
    resize(560, 600);

    QObject::connect(&keyer, &WinKeyer::stateChanged, this, &SettingsDialog::followKeyer);
    QObject::connect(&settings, &AppSettings::changed, this, &SettingsDialog::showMacros);
    followKeyer();
}

QWidget *SettingsDialog::generalTab() {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);

    auto *station = new QGroupBox(QStringLiteral("My station"));
    auto *stationForm = new QFormLayout(station);
    call = new QLineEdit;
    grid = new QLineEdit;
    callProblem = problemLabel(QStringLiteral("Not saved: use letters, digits and /"));
    gridProblem = problemLabel(QStringLiteral("Not saved: use 4 or 6 characters, like EN82 or EN82AB"));
    stationForm->addRow(QStringLiteral("My call"), call);
    stationForm->addRow(QString(), callProblem);
    stationForm->addRow(QStringLiteral("Grid square (optional)"), grid);
    stationForm->addRow(QString(), gridProblem);
    QObject::connect(call, &QLineEdit::textEdited, this,
                     [this](const QString &text) { callProblem->setVisible(!settings.updateCall(text)); });
    QObject::connect(grid, &QLineEdit::textEdited, this,
                     [this](const QString &text) { gridProblem->setVisible(!settings.updateGrid(text)); });
    layout->addWidget(station);

    auto *keyerBox = new QGroupBox(QStringLiteral("Keyer"));
    auto *keyerLayout = new QVBoxLayout(keyerBox);
    lockedNote = new QLabel(QStringLiteral("Disconnect to change these."));
    keyerLayout->addWidget(lockedNote);
    auto *portRow = new QHBoxLayout;
    port = new QComboBox;
    port->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    lookAgain = new QPushButton(QStringLiteral("Look for keyers again"));
    portRow->addWidget(new QLabel(QStringLiteral("Port")));
    portRow->addWidget(port, 1);
    portRow->addWidget(lookAgain);
    keyerLayout->addLayout(portRow);
    QObject::connect(lookAgain, &QPushButton::clicked, this, &SettingsDialog::refreshPorts);
    QObject::connect(port, &QComboBox::activated, this, [this](int row) {
        const QString path = port->itemData(row).toString();
        if (!path.isEmpty()) settings.setPort(path);
    });
    keyerLayout->addWidget(new QLabel(QStringLiteral("Stop bits")));
    stopBits = choices(keyerLayout, {{1, QStringLiteral("1 (Mortty)")}, {2, QStringLiteral("2 (K1EL WinKeyer)")}});
    QObject::connect(stopBits, &QButtonGroup::idClicked, this,
                     [this](int id) { settings.setTwoStopBits(id == 2); });
    layout->addWidget(keyerBox);

    auto *knobBox = new QGroupBox(QStringLiteral("Keyer's speed knob"));
    auto *knobLayout = new QHBoxLayout(knobBox);
    auto addSpeed = [&](const QString &name, const QString &accessibleName) {
        auto *box = new QSpinBox;
        box->setSuffix(QStringLiteral(" WPM"));
        box->setKeyboardTracking(false);  // not while a number is half typed
        box->setAccessibleName(accessibleName);
        knobLayout->addWidget(new QLabel(name));
        knobLayout->addWidget(box);
        knobLayout->addSpacing(12);
        return box;
    };
    knobLowest = addSpeed(QStringLiteral("Minimum"), QStringLiteral("Knob minimum speed"));
    knobHighest = addSpeed(QStringLiteral("Maximum"), QStringLiteral("Knob maximum speed"));
    knobInterval = addSpeed(QStringLiteral("Interval"), QStringLiteral("Knob interval"));
    knobInterval->setRange(1, 5);
    knobLayout->addStretch();
    showKnob();
    for (QSpinBox *box : {knobLowest, knobHighest}) {
        QObject::connect(box, &QSpinBox::valueChanged, this, [this] {
            settings.setKnobRange(knobLowest->value(), knobHighest->value());
            showKnob();
        });
    }
    QObject::connect(knobInterval, &QSpinBox::valueChanged, this,
                     [this](int interval) { settings.setKnobInterval(interval); });
    layout->addWidget(knobBox);

    auto *logBox = new QGroupBox(QStringLiteral("Log"));
    auto *logForm = new QFormLayout(logBox);
    logForm->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    logName = new QLineEdit;
    logName->setAccessibleName(QStringLiteral("Log file name"));
    logNameProblem = problemLabel(QStringLiteral("Not saved: enter a file name without / \\ or :"));
    logFolder = new QLineEdit;
    logFolder->setReadOnly(true);
    logFolder->setAccessibleName(QStringLiteral("Log folder"));
    auto *choose = new QPushButton(QStringLiteral("Choose…"));
    auto *folderRow = new QHBoxLayout;
    folderRow->addWidget(logFolder, 1);
    folderRow->addWidget(choose);
    logForm->addRow(QStringLiteral("File name (ADIF)"), logName);
    logForm->addRow(QString(), logNameProblem);
    logForm->addRow(QStringLiteral("Folder"), folderRow);
    QObject::connect(logName, &QLineEdit::textEdited, this,
                     [this](const QString &text) { logNameProblem->setVisible(!settings.setLogName(text)); });
    QObject::connect(logName, &QLineEdit::editingFinished, this, [this] {  // show the .adi, or the name still in use
        logName->setText(settings.logName());
        logNameProblem->hide();
    });
    QObject::connect(choose, &QPushButton::clicked, this, [this] {
        const QString chosen =
            QFileDialog::getExistingDirectory(this, QStringLiteral("Folder for the log"), settings.logFolder());
        if (chosen.isEmpty()) return;
        settings.setLogFolder(chosen);
        logFolder->setText(QDir::toNativeSeparators(chosen));
    });
    layout->addWidget(logBox);

    auto *colorsBox = new QGroupBox(QStringLiteral("Appearance"));
    auto *colorsLayout = new QHBoxLayout(colorsBox);
    appearance = choices(colorsLayout, {{int(Appearance::System), QStringLiteral("System")},
                                        {int(Appearance::Light), QStringLiteral("Light")},
                                        {int(Appearance::Dark), QStringLiteral("Dark")}});
    colorsLayout->addStretch();
    QObject::connect(appearance, &QButtonGroup::idClicked, this,
                     [this](int id) { settings.setAppearance(Appearance(id)); });
    layout->addWidget(colorsBox);
    layout->addStretch();
    return page;
}

QWidget *SettingsDialog::macrosTab() {
    auto *inside = new QWidget;
    macroRows = new QGridLayout(inside);
    macroRows->setColumnStretch(2, 1);
    auto *scroll = new QScrollArea;
    scroll->setWidget(inside);
    scroll->setWidgetResizable(true);
    showMacros();
    return scroll;
}

void SettingsDialog::showEvent(QShowEvent *event) {
    call->setText(settings.myCall());
    grid->setText(settings.grid());
    callProblem->hide();
    gridProblem->hide();
    stopBits->button(settings.twoStopBits() ? 2 : 1)->setChecked(true);
    appearance->button(int(settings.appearance()))->setChecked(true);
    logName->setText(settings.logName());
    logNameProblem->hide();
    logFolder->setText(QDir::toNativeSeparators(settings.logFolder()));
    showKnob();
    refreshPorts();
    QDialog::showEvent(event);
}

/// Each end stops short of the other, so the range can't be empty.
void SettingsDialog::showKnob() {
    const QSignalBlocker quietLowest(knobLowest), quietHighest(knobHighest), quietInterval(knobInterval);
    knobLowest->setRange(5, settings.knobHighest() - 1);
    knobHighest->setRange(settings.knobLowest() + 1, 60);
    knobLowest->setValue(settings.knobLowest());
    knobHighest->setValue(settings.knobHighest());
    knobInterval->setValue(settings.knobInterval());
}

void SettingsDialog::refreshPorts() {
    const QList<SerialPort::Info> found = SerialPort::availablePorts();
    QString shown = settings.port();
    if (shown.isEmpty() && !found.isEmpty()) shown = found.first().path;
    port->clear();
    if (shown.isEmpty()) port->addItem(QStringLiteral("No keyer found"));
    const bool missing = std::none_of(found.begin(), found.end(),
                                      [&](const SerialPort::Info &info) { return info.path == shown; });
    if (!shown.isEmpty() && missing) port->addItem(shown + QStringLiteral(" (not found)"), shown);
    for (const SerialPort::Info &info : found) port->addItem(info.name, info.path);
    port->setCurrentIndex(std::max(0, port->findData(shown)));
}

void SettingsDialog::followKeyer() {
    const KeyerState &state = keyer.state();
    const bool idle = !state.isConnected && !state.isConnecting;
    lockedNote->setVisible(!idle);
    port->setEnabled(idle);
    lookAgain->setEnabled(idle);
    for (QAbstractButton *button : stopBits->buttons()) button->setEnabled(idle);
}

void SettingsDialog::showMacros() {
    // Later, not now: this can run inside a click on one of these buttons.
    while (QLayoutItem *item = macroRows->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    const QList<Macro> &macros = settings.macros();
    for (int i = 0; i < macros.size(); ++i) {
        const Macro &macro = macros[i];
        auto *key = new QLabel(QStringLiteral("F%1").arg(i + 1));
        key->setEnabled(false);
        auto *label = new QLabel(macro.isEmpty() ? QString() : macro.label);
        label->setMinimumWidth(60);
        auto *text = new QLabel(macro.isEmpty() ? QStringLiteral("(empty)") : macro.message);
        if (auto missing = macro.missing(previewValues(settings))) {
            text->setText(text->text().toHtmlEscaped() +
                          QStringLiteral("<br><span style='color:#d03030'>%1</span>").arg(*missing));
            text->setTextFormat(Qt::RichText);
        } else {
            text->setTextFormat(Qt::PlainText);
        }
        auto *edit = new QPushButton(QStringLiteral("Edit…"));
        edit->setAccessibleName(QStringLiteral("Edit macro %1").arg(i + 1));
        QObject::connect(edit, &QPushButton::clicked, this, [this, i] {
            MacroEditor editor(settings, i, this);
            editor.exec();
        });
        macroRows->addWidget(key, i, 0);
        macroRows->addWidget(label, i, 1);
        macroRows->addWidget(text, i, 2);
        macroRows->addWidget(edit, i, 3);
    }
    macroRows->setRowStretch(int(macros.size()), 1);
}

MacroEditor::MacroEditor(AppSettings &settings, int index, QWidget *parent)
    : QDialog(parent), settings(settings), index(index) {
    setWindowTitle(QStringLiteral("Macro %1").arg(index + 1));
    const Macro &old = settings.macros()[index];
    label = new QLineEdit(old.label);
    label->setMaxLength(Macro::maxLabel);
    message = new MessageBox(old.message);
    message->setAccessibleName(QStringLiteral("Message"));
    problem = problemLabel(QString());
    preview = new QLabel;
    preview->setWordWrap(true);
    preview->setEnabled(false);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    form->addRow(QStringLiteral("Label"), label);
    form->addRow(QStringLiteral("Message"), message);
    auto *tags = new QHBoxLayout;
    tags->addWidget(new QLabel(QStringLiteral("Insert:")));
    const std::tuple<QString, QString, QString> choices[] = {
        {Macro::myCall, QStringLiteral("My call"), QStringLiteral("Your call, from Settings")},
        {Macro::station, QStringLiteral("Station"), QStringLiteral("The call in the Station box")},
        {Macro::number, QStringLiteral("QSO number"), QStringLiteral("The next QSO number, like 001")},
        {Macro::name, QString(), QStringLiteral("The name in the Name box")},
        {Macro::grid, QString(), QStringLiteral("Your grid square, from Settings")},
        {Macro::log, QString(), QStringLiteral("Logs the contact after sending, like the Log button")},
        {Macro::tx, QString(), QStringLiteral("Sends at once, instead of filling the text box")},
    };
    for (const auto &[tag, title, tip] : choices) {
        auto *button = new QPushButton(title.isEmpty() ? tag : tag + QStringLiteral("  ") + title);
        button->setAutoDefault(false);
        button->setToolTip(tip);
        QObject::connect(button, &QPushButton::clicked, this, [this, tag = tag] { insert(tag); });
        tags->addWidget(button);
    }
    tags->addStretch();
    form->addRow(QString(), tags);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    save = buttons->button(QDialogButtonBox::Save);
    QObject::connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        this->settings.updateMacro(this->index, {label->text().trimmed(), message->toPlainText()});
        accept();
    });

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(problem);
    layout->addWidget(preview);
    layout->addWidget(buttons);

    QObject::connect(label, &QLineEdit::textChanged, this, &MacroEditor::check);
    QObject::connect(message, &QPlainTextEdit::textChanged, this, &MacroEditor::check);
    check();
}

void MacroEditor::insert(const QString &tag) {
    // {TX} only works at the end, so that's where it goes.
    if (tag == Macro::tx) message->moveCursor(QTextCursor::End);
    message->insertPlainText(tag);
    message->setFocus();
}

void MacroEditor::check() {
    const Macro macro{label->text().trimmed(), message->toPlainText()};
    std::optional<QString> issue = macro.problem();
    if (!issue && !macro.isEmpty() && macro.label.isEmpty()) issue = QStringLiteral("Enter a label.");
    problem->setText(issue.value_or(QString()));
    problem->setVisible(issue.has_value());
    save->setEnabled(!issue);

    QString text;
    if (macro.isEmpty()) {
        text = QStringLiteral("Empty: the button does nothing.");
    } else if (auto missing = macro.missing(previewValues(settings))) {
        text = *missing;
    } else {
        text = (macro.sends() ? QStringLiteral("Sends now: ") : QStringLiteral("Fills the box: ")) +
               macro.expand(previewValues(settings)).toUpper();
        if (macro.logs()) text += QStringLiteral("\nThen logs the contact.");
    }
    preview->setText(text);
}
