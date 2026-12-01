#ifndef RM_UIHELPERS_H
#define RM_UIHELPERS_H

#include <QDate>
#include <QFont>
#include <QString>
#include <QVariant>

#include <functional>

class QComboBox;
class QDateEdit;
class QDialog;
class QLabel;
class QLineEdit;
class QStandardItem;
class QTableView;
class QWidget;

#include <QScrollArea>

namespace rm {

struct Currency;

namespace ui {

// For tests, which run where message boxes can't be shown. While a handler is set, confirm() returns what it
// returns, and showError() and showInfo() pass it their text instead of opening a box. Pass nullptr to remove it.
void setMessageHandlerForTests(std::function<bool(const QString &)> handler);

// A read-only table set up the same way everywhere: whole rows selected, one at a time.
// It keeps room for a few rows however small the window is.
QTableView *tableView(QWidget *parent = nullptr);
// A read-only cell. Numbers are right-aligned. The id, if any, is kept in Qt::UserRole.
QStandardItem *cell(const QString &text, bool number = false, const QVariant &id = QVariant());
// The id in Qt::UserRole of the first column of the selected row, or 0.
qint64 selectedId(QTableView *table);
// Selects the row whose first column has this id. Returns false if there is none.
bool selectId(QTableView *table, qint64 id);

// A date box with a calendar, showing dates as 2026-11-15.
QDateEdit *dateEdit(const QDate &date, QWidget *parent = nullptr);
// Selects the item with this data, or the first item if there is none.
void selectData(QComboBox *combo, const QVariant &data);

// "NT$ 3,900"
QString money(const Currency &currency, qint64 minor);

// A label that always shows its text as plain text (NFR-6). QLabel otherwise guesses, and would treat text
// that looks like HTML as formatting.
QLabel *plainLabel(const QString &text = QString(), QWidget *parent = nullptr);

// Plain-text labels in the theme's fonts (FR-T2, UI-DESIGN.md section 2).
// The heading of a page: heading style, large.
QLabel *headingLabel(const QString &text, QWidget *parent = nullptr);
// The title of a section or of a dialog: heading style, normal size.
QLabel *titleLabel(const QString &text, QWidget *parent = nullptr);
// A key figure, such as a bill's total: heading style, large.
QLabel *figureLabel(const QString &text = QString(), QWidget *parent = nullptr);
// A hint or note under a form: text style, small. It wraps.
QLabel *hintLabel(const QString &text, QWidget *parent = nullptr);

// A plain-text label for messages inside a form. Hidden while empty. An error shows in red, other messages in
// green.
QLabel *messageLabel(QWidget *parent = nullptr);
void setMessage(QLabel *label, const QString &text, bool isError = true);

// The dark band with the logo and the program's name at the top of the sign-in, set-up, activation and lock
// windows, with a line under the name if given.
QWidget *brandBanner(const QString &subtitle = QString(), QWidget *parent = nullptr);

// Message boxes that show their text as plain text.
void showError(QWidget *parent, const QString &message);
void showInfo(QWidget *parent, const QString &message);
bool confirm(QWidget *parent, const QString &question);

// A password box.
QLineEdit *passwordEdit(QWidget *parent = nullptr);

// A fixed-width font for codes and keys.
QFont codeFont();

// Holds a page or a tab's content. The content fills the space there is, and only scrolls when the window is smaller
// than the content's minimum size, so tables and boxes are never squeezed over each other. (QScrollArea's own
// resizing uses the content's preferred height as soon as it has wrapping text, so it would scroll content that
// fits.)
class FitScroll : public QScrollArea
{
public:
    explicit FitScroll(QWidget *content, QWidget *parent = nullptr);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void fit();
};

// Lays `owner` out as a FitScroll filling it, and returns the widget to put the content on: for a tab taller than a
// small window, so that it scrolls on its own and the rest of the page doesn't have to.
QWidget *scrollingContent(QWidget *owner);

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
