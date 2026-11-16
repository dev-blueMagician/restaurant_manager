#ifndef RM_UIHELPERS_H
#define RM_UIHELPERS_H

#include <QFont>
#include <QString>

class QDialog;
class QLabel;
class QLineEdit;
class QWidget;

namespace rm {
namespace ui {

// A label that always shows its text as plain text (NFR-6). QLabel otherwise guesses, and would treat text
// that looks like HTML as formatting.
QLabel *plainLabel(const QString &text = QString(), QWidget *parent = nullptr);

// A bold, larger plain-text label for the top of a screen or dialog.
QLabel *headingLabel(const QString &text, QWidget *parent = nullptr);

// A plain-text label for messages inside a form. Hidden while empty.
QLabel *messageLabel(QWidget *parent = nullptr);
void setMessage(QLabel *label, const QString &text, bool isError = true);

// Message boxes that show their text as plain text.
void showError(QWidget *parent, const QString &message);
void showInfo(QWidget *parent, const QString &message);
bool confirm(QWidget *parent, const QString &question);

// A password box.
QLineEdit *passwordEdit(QWidget *parent = nullptr);

// A fixed-width font for codes and keys.
QFont codeFont();

// Removes the "?" button Windows puts in dialog title bars.
void prepareDialog(QDialog *dialog);

// "0:30", "15:00"
QString formatWait(int seconds);

// Shows the wait cursor while it exists.
class BusyCursor
{
public:
    BusyCursor();
    ~BusyCursor();

private:
    BusyCursor(const BusyCursor &);
    BusyCursor &operator=(const BusyCursor &);
};

} // namespace ui
} // namespace rm

#endif
