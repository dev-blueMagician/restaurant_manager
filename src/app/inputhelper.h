#ifndef RM_INPUTHELPER_H
#define RM_INPUTHELPER_H

#include <QDialog>
#include <QObject>

class QComboBox;

namespace rm {
namespace ui {

// The keyboard help of FR-X1 to FR-X3, for every window of the program. Installed once on the application, it:
// - makes every drop-down list a search box (FR-X1)
// - makes Ctrl and + or - step the number in the box or table cell with the cursor (FR-X2)
// - runs the hotkeys (FR-X3) on whatever window is in front, and shows the guide on F1.
//
// The hotkeys find their buttons by name, so a page needs no code of its own: Ctrl+N clicks the visible button
// whose object name starts with "new" (newBill, newSupplier...), Ctrl+S one named "save" or "save..." (not savePdf
// or saveCsv), Ctrl+Enter "saveNext", Ctrl+P "print", and Ctrl+F goes to a box named "search" or "...Filter". F5
// calls refresh() on every visible widget that has it.
class InputHelper : public QObject
{
    Q_OBJECT

public:
    enum class Hotkey { New, Save, SaveNext, Search, Print, Refresh };

    explicit InputHelper(QObject *parent = nullptr);
    ~InputHelper() override;

    // Makes a drop-down list searchable: typing lists the items that contain the text, ignoring capitals, and only
    // an item of the list can be chosen. Leaving the box with text that is no item puts back the chosen one, unless
    // exactly one item contains the text, which is then chosen.
    static void makeSearchable(QComboBox *combo);

    // What Ctrl and + (delta 1) or - (delta -1) does to the text of a box: "2" to "3", "1.5 kg" to "2.5 kg", "" to
    // "1". It never goes below 0. Returns a null string if the text isn't a number.
    static QString stepNumber(const QString &text, int delta);

    // Runs a hotkey on a window, as if it had been pressed there. Returns false if nothing on the window takes it.
    static bool runHotkey(Hotkey key, QWidget *window);

    // The hotkey's text for tooltips, such as "Ctrl+N".
    static QString hotkeyText(Hotkey key);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    static bool stepFocused(int delta);
};

// The hotkey guide (F1): every hotkey and what it does.
class HotkeyGuide : public QDialog
{
    Q_OBJECT

public:
    explicit HotkeyGuide(QWidget *parent = nullptr);
    int rowCount() const;

private:
    int m_rows;
};

} // namespace ui
} // namespace rm

#endif
