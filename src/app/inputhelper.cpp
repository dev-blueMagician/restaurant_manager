#include "inputhelper.h"

#include "texts.h"
#include "theme.h"
#include "uihelpers.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QCompleter>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMetaMethod>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace rm {
namespace ui {

namespace {

const char kSearchable[] = "rmSearchable";
const char kTooltipDone[] = "rmHotkeyTooltip";

bool isNewButton(const QString &name)
{
    return name.size() > 3 && name.startsWith(QLatin1String("new")) && name.at(3).isUpper();
}

bool isSaveButton(const QString &name)
{
    if (name == QLatin1String("save"))
        return true;
    return name.size() > 4 && name.startsWith(QLatin1String("save")) && name.at(4).isUpper()
        && name != QLatin1String("savePdf") && name != QLatin1String("saveCsv") && name != QLatin1String("saveNext");
}

bool matches(InputHelper::Hotkey key, const QString &name)
{
    switch (key) {
    case InputHelper::Hotkey::New:
        return isNewButton(name);
    case InputHelper::Hotkey::Save:
        return isSaveButton(name);
    case InputHelper::Hotkey::SaveNext:
        return name == QLatin1String("saveNext");
    case InputHelper::Hotkey::Print:
        return name == QLatin1String("print");
    case InputHelper::Hotkey::Search:
        return name == QLatin1String("search") || name.endsWith(QLatin1String("Filter"));
    case InputHelper::Hotkey::Refresh:
        break;
    }
    return false;
}

// How many levels up from `widget` its nearest ancestor shared with `other` is: smaller means closer.
int distance(QWidget *widget, QWidget *other)
{
    if (!other)
        return 1000;
    int up = 0;
    for (QWidget *w = widget; w; w = w->parentWidget(), ++up) {
        if (w->isAncestorOf(other) || w == other)
            return up;
    }
    return 1000;
}

bool isUsable(QWidget *w)
{
    return w->isVisible() && w->isEnabled();
}

// The first widget in a layout item that takes the cursor.
QWidget *firstFocusable(QLayoutItem *item)
{
    if (!item)
        return nullptr;
    if (QWidget *widget = item->widget())
        return widget->focusPolicy() != Qt::NoFocus ? widget : nullptr;
    if (QLayout *layout = item->layout()) {
        for (int i = 0; i < layout->count(); ++i) {
            if (QWidget *widget = firstFocusable(layout->itemAt(i)))
                return widget;
        }
    }
    return nullptr;
}

// The layout, within `layout`, that holds `widget` as one of its own items.
QLayout *layoutHolding(QLayout *layout, QWidget *widget)
{
    if (!layout)
        return nullptr;
    if (layout->indexOf(widget) >= 0)
        return layout;
    for (int i = 0; i < layout->count(); ++i) {
        if (QLayout *found = layoutHolding(layout->itemAt(i)->layout(), widget))
            return found;
    }
    return nullptr;
}

// A label with an Alt key (such as "Target &food cost:") that wasn't given the box it names would show the "&".
// Its box is the field of its row in a form, or otherwise the next box after it in its row.
void giveBuddy(QLabel *label)
{
    if (label->buddy() || !label->parentWidget())
        return;
    static const QRegularExpression mnemonic(QStringLiteral("&[^&\\s]"));
    if (!label->text().contains(mnemonic))
        return;
    QLayout *layout = layoutHolding(label->parentWidget()->layout(), label);
    if (!layout)
        return;
    QWidget *buddy = nullptr;
    if (QFormLayout *form = qobject_cast<QFormLayout *>(layout)) {
        int row = -1;
        QFormLayout::ItemRole role = QFormLayout::LabelRole;
        form->getWidgetPosition(label, &row, &role);
        if (row >= 0 && role == QFormLayout::LabelRole)
            buddy = firstFocusable(form->itemAt(row, QFormLayout::FieldRole));
    } else {
        for (int i = layout->indexOf(label) + 1; i < layout->count() && !buddy; ++i)
            buddy = firstFocusable(layout->itemAt(i));
    }
    if (buddy)
        label->setBuddy(buddy);
}

} // namespace

InputHelper::InputHelper(QObject *parent)
    : QObject(parent)
{
    qApp->installEventFilter(this);
}

InputHelper::~InputHelper()
{
    if (qApp)
        qApp->removeEventFilter(this);
}

void InputHelper::makeSearchable(QComboBox *combo)
{
    if (combo->property(kSearchable).toBool())
        return;
    combo->setProperty(kSearchable, true);
    combo->setEditable(true);
    combo->setInsertPolicy(QComboBox::NoInsert);
    QCompleter *completer = combo->completer();
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    // Choosing from the list chooses the item, as a click on a plain drop-down would.
    connect(completer, static_cast<void (QCompleter::*)(const QString &)>(&QCompleter::activated), combo,
            [combo](const QString &text) {
                const int index = combo->findText(text, Qt::MatchFixedString);
                if (index < 0)
                    return;
                if (index != combo->currentIndex())
                    combo->setCurrentIndex(index);
                emit combo->activated(index);
            });
    // Only items of the list: leaving the box with other text puts back the chosen item.
    connect(combo->lineEdit(), &QLineEdit::editingFinished, combo, [combo]() {
        const QString text = combo->lineEdit()->text().trimmed();
        int index = text.isEmpty() ? -1 : combo->findText(text, Qt::MatchFixedString);
        if (index < 0 && !text.isEmpty()) {
            int found = -1;
            for (int i = 0; i < combo->count(); ++i) {
                if (combo->itemText(i).contains(text, Qt::CaseInsensitive)) {
                    if (found >= 0) {
                        found = -2;
                        break;
                    }
                    found = i;
                }
            }
            index = found >= 0 ? found : -1;
        }
        if (index >= 0 && index != combo->currentIndex()) {
            combo->setCurrentIndex(index);
            emit combo->activated(index);
        } else {
            combo->lineEdit()->setText(combo->currentIndex() >= 0 ? combo->itemText(combo->currentIndex()) : QString());
        }
    });
}

QString InputHelper::stepNumber(const QString &text, int delta)
{
    static const QRegularExpression number(
        QStringLiteral("^\\s*([0-9][0-9,]*)?(\\.[0-9]*)?(\\s*)(.*?)\\s*$"));
    const QRegularExpressionMatch m = number.match(text);
    if (!m.hasMatch())
        return QString();
    QString whole = m.captured(1);
    const QString fraction = m.captured(2);
    const QString unit = m.captured(4);
    if (whole.isEmpty() && fraction.isEmpty() && !unit.isEmpty())
        return QString(); // words, not a number
    if (!unit.isEmpty() && unit.at(0).isDigit())
        return QString();
    const bool grouped = whole.contains(QLatin1Char(','));
    whole.remove(QLatin1Char(','));
    const qint64 value = whole.isEmpty() ? 0 : whole.toLongLong();
    qint64 next = value + delta;
    const bool hasFraction = fraction.size() > 1 && fraction.mid(1).toLongLong() > 0;
    QString result;
    if (next < 0 || (next == 0 && delta < 0 && hasFraction && value == 0)) {
        result = QStringLiteral("0");
    } else {
        result = grouped ? QLocale(QLocale::English).toString(next) : QString::number(next);
        result += fraction;
    }
    if (!unit.isEmpty())
        result += (m.captured(3).isEmpty() ? QString() : QStringLiteral(" ")) + unit;
    return result;
}

bool InputHelper::stepFocused(int delta)
{
    QWidget *focus = QApplication::focusWidget();
    if (!focus)
        return false;
    if (QAbstractSpinBox *spin = qobject_cast<QAbstractSpinBox *>(focus)) {
        spin->stepBy(delta);
        return true;
    }
    if (QLineEdit *edit = qobject_cast<QLineEdit *>(focus)) {
        if (QAbstractSpinBox *spin = qobject_cast<QAbstractSpinBox *>(edit->parentWidget())) {
            spin->stepBy(delta);
            return true;
        }
        if (qobject_cast<QComboBox *>(edit->parentWidget()) || edit->isReadOnly()
            || edit->echoMode() != QLineEdit::Normal)
            return false;
        const QString next = stepNumber(edit->text(), delta);
        if (next.isNull())
            return false;
        edit->setText(next);
        return true;
    }
    if (QAbstractItemView *view = qobject_cast<QAbstractItemView *>(focus)) {
        const QModelIndex index = view->currentIndex();
        if (!index.isValid() || !(index.flags() & Qt::ItemIsEditable))
            return false;
        const QString next = stepNumber(index.data(Qt::EditRole).toString(), delta);
        if (next.isNull())
            return false;
        view->model()->setData(index, next, Qt::EditRole);
        return true;
    }
    return false;
}

bool InputHelper::runHotkey(Hotkey key, QWidget *window)
{
    if (!window)
        return false;
    if (key == Hotkey::Refresh) {
        bool ran = false;
        for (QWidget *w : window->findChildren<QWidget *>()) {
            if (!w->isVisible())
                continue;
            const int method = w->metaObject()->indexOfMethod("refresh()");
            if (method >= 0 && w->metaObject()->method(method).methodType() == QMetaMethod::Slot) {
                QMetaObject::invokeMethod(w, "refresh");
                ran = true;
            }
        }
        return ran;
    }
    QWidget *focus = QApplication::focusWidget();
    QWidget *best = nullptr;
    int bestDistance = 0;
    for (QWidget *w : window->findChildren<QWidget *>()) {
        if (!isUsable(w) || !matches(key, w->objectName()))
            continue;
        const bool fits = key == Hotkey::Search ? (qobject_cast<QLineEdit *>(w) || qobject_cast<QComboBox *>(w))
                                                : qobject_cast<QAbstractButton *>(w) != nullptr;
        if (!fits)
            continue;
        // A plain "save" (a dialog's Save button) wins; otherwise the one nearest the cursor.
        int d = distance(w, focus);
        if (key == Hotkey::Save && w->objectName() == QLatin1String("save"))
            d = -1;
        if (!best || d < bestDistance) {
            best = w;
            bestDistance = d;
        }
    }
    if (!best)
        return false;
    if (key == Hotkey::Search) {
        best->setFocus(Qt::ShortcutFocusReason);
        if (QLineEdit *edit = qobject_cast<QLineEdit *>(best))
            edit->selectAll();
        else if (QComboBox *combo = qobject_cast<QComboBox *>(best)) {
            if (combo->lineEdit())
                combo->lineEdit()->selectAll();
        }
        return true;
    }
    static_cast<QAbstractButton *>(best)->click();
    return true;
}

QString InputHelper::hotkeyText(Hotkey key)
{
    switch (key) {
    case Hotkey::New:
        return QStringLiteral("Ctrl+N");
    case Hotkey::Save:
        return QStringLiteral("Ctrl+S");
    case Hotkey::SaveNext:
        return QStringLiteral("Ctrl+Enter");
    case Hotkey::Search:
        return QStringLiteral("Ctrl+F");
    case Hotkey::Print:
        return QStringLiteral("Ctrl+P");
    case Hotkey::Refresh:
        break;
    }
    return QStringLiteral("F5");
}

bool InputHelper::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Polish && watched->isWidgetType()) {
        if (QComboBox *combo = qobject_cast<QComboBox *>(watched))
            makeSearchable(combo);
        else if (QLabel *label = qobject_cast<QLabel *>(watched))
            giveBuddy(label);
        else if (QAbstractButton *button = qobject_cast<QAbstractButton *>(watched)) {
            polishButton(button);
            if (!button->property(kTooltipDone).toBool()) {
                button->setProperty(kTooltipDone, true);
                for (Hotkey key : { Hotkey::New, Hotkey::Save, Hotkey::SaveNext, Hotkey::Print }) {
                    if (matches(key, button->objectName())) {
                        const QString tip = button->toolTip();
                        button->setToolTip(tip.isEmpty() ? hotkeyText(key)
                                                         : QStringLiteral("%1 (%2)").arg(tip, hotkeyText(key)));
                    }
                }
            }
        }
        return false;
    }
    // FR-X1: entering a searchable list, by a click as much as by Tab, selects what it shows, so what is typed
    // replaces it rather than being mixed into the old choice. (A click otherwise just places the cursor in it.)
    // Not when its own list of suggestions closes, which happens while typing, nor when the window comes back.
    // The focus goes to the list itself, which hands it to its text box directly, past this filter.
    if (event->type() == QEvent::FocusIn) {
        QComboBox *combo = qobject_cast<QComboBox *>(watched);
        if (!combo)
            combo = watched->isWidgetType() ? qobject_cast<QComboBox *>(static_cast<QWidget *>(watched)->parentWidget())
                                            : nullptr;
        const Qt::FocusReason reason = static_cast<QFocusEvent *>(event)->reason();
        if (combo && combo->lineEdit() && combo->property(kSearchable).toBool() && reason != Qt::PopupFocusReason
            && reason != Qt::ActiveWindowFocusReason) {
            QLineEdit *edit = combo->lineEdit();
            // After the click that gave the focus has placed the cursor.
            QTimer::singleShot(0, edit, [edit]() {
                if (edit->hasFocus())
                    edit->selectAll();
            });
        }
        return false;
    }
    // A button named after it was first styled, such as a dialog's Save, gets its look when shown.
    if (event->type() == QEvent::Show) {
        if (QAbstractButton *button = qobject_cast<QAbstractButton *>(watched))
            polishButton(button);
        return false;
    }
    if (event->type() != QEvent::KeyPress || !watched->isWidgetType())
        return false;
    // Key presses travel up from the focused widget; act once, where they start.
    QWidget *widget = static_cast<QWidget *>(watched);
    QWidget *focus = QApplication::focusWidget();
    if (focus ? widget != focus : !widget->isWindow())
        return false;
    QKeyEvent *key = static_cast<QKeyEvent *>(event);
    const Qt::KeyboardModifiers mods = key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier);
    const bool ctrl = mods & Qt::ControlModifier;
    if (ctrl && !(mods & Qt::AltModifier)) {
        switch (key->key()) {
        case Qt::Key_Plus:
        case Qt::Key_Equal:
            return stepFocused(1);
        case Qt::Key_Minus:
        case Qt::Key_Underscore:
            return stepFocused(-1);
        default:
            break;
        }
    }
    QWidget *window = QApplication::activeWindow() ? QApplication::activeWindow() : widget->window();
    if (mods == Qt::NoModifier && key->key() == Qt::Key_F1) {
        HotkeyGuide guide(window);
        guide.exec();
        return true;
    }
    if (mods == Qt::NoModifier && key->key() == Qt::Key_F5)
        return runHotkey(Hotkey::Refresh, window);
    if (mods != Qt::ControlModifier)
        return false;
    switch (key->key()) {
    case Qt::Key_N:
        return runHotkey(Hotkey::New, window);
    case Qt::Key_S:
        return runHotkey(Hotkey::Save, window);
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return runHotkey(Hotkey::SaveNext, window);
    case Qt::Key_F:
        return runHotkey(Hotkey::Search, window);
    case Qt::Key_P:
        return runHotkey(Hotkey::Print, window);
    default:
        break;
    }
    return false;
}

// --- HotkeyGuide ---

HotkeyGuide::HotkeyGuide(QWidget *parent)
    : QDialog(parent)
    , m_rows(0)
{
    prepareDialog(this);
    setObjectName(QStringLiteral("hotkeyGuide"));
    setWindowTitle(T("inputhelper.guide_title"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(titleLabel(T("inputhelper.guide_title")));
    QTableWidget *table = new QTableWidget(0, 2);
    table->setObjectName(QStringLiteral("hotkeys"));
    table->setHorizontalHeaderLabels(QStringList() << T("inputhelper.key") << T("inputhelper.what_it_does"));
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    const struct
    {
        const char *key; // a text key, or the key's name when it isn't translated
        const char *what;
    } rows[] = {
        { nullptr, "inputhelper.section_everywhere" },
        { "F1", "inputhelper.f1" },
        { "inputhelper.ctrl_1_to_9", "inputhelper.go_to_page" },
        { "Ctrl+L", "inputhelper.lock" },
        { "F5", "inputhelper.refresh" },
        { "Esc", "inputhelper.close_window" },
        { nullptr, "inputhelper.section_boxes" },
        { "inputhelper.type_in_list", "inputhelper.type_in_list_what" },
        { "inputhelper.ctrl_plus", "inputhelper.add_one" },
        { "inputhelper.ctrl_minus", "inputhelper.take_one" },
        { "inputhelper.tab", "inputhelper.next_box" },
        { nullptr, "inputhelper.section_pages" },
        { "Ctrl+N", "inputhelper.new" },
        { "Ctrl+S", "inputhelper.save" },
        { "Ctrl+Enter", "inputhelper.save_next" },
        { "Ctrl+F", "inputhelper.search" },
        { "Ctrl+P", "inputhelper.print" },
        { nullptr, "inputhelper.section_bills" },
        { "Enter", "inputhelper.bill_enter" },
        { "inputhelper.ctrl_plus_minus", "inputhelper.bill_quantity" },
        { "Delete", "inputhelper.bill_delete" },
    };
    const QFont heading = themeFont(FontStyle::Heading, FontSize::Normal);
    for (const auto &r : rows) {
        const int row = table->rowCount();
        table->insertRow(row);
        if (!r.key) {
            QTableWidgetItem *item = new QTableWidgetItem(T(r.what));
            item->setFont(heading);
            table->setItem(row, 0, item);
            table->setSpan(row, 0, 1, 2);
            continue;
        }
        const QString key = QString::fromLatin1(r.key);
        table->setItem(row, 0, new QTableWidgetItem(key.contains(QLatin1Char('.')) ? T(r.key) : key));
        table->setItem(row, 1, new QTableWidgetItem(T(r.what)));
        ++m_rows;
    }
    table->resizeColumnsToContents();
    layout->addWidget(table, 1);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    resize(620, 520);
}

int HotkeyGuide::rowCount() const
{
    return m_rows;
}

} // namespace ui
} // namespace rm
