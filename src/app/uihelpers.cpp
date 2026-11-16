#include "uihelpers.h"

#include <QApplication>
#include <QDialog>
#include <QFontDatabase>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>

namespace rm {
namespace ui {

QLabel *plainLabel(const QString &text, QWidget *parent)
{
    QLabel *label = new QLabel(parent);
    label->setTextFormat(Qt::PlainText);
    label->setText(text);
    return label;
}

QLabel *headingLabel(const QString &text, QWidget *parent)
{
    QLabel *label = plainLabel(text, parent);
    QFont font = label->font();
    font.setBold(true);
    font.setPointSizeF(font.pointSizeF() * 1.4);
    label->setFont(font);
    return label;
}

QLabel *messageLabel(QWidget *parent)
{
    QLabel *label = plainLabel(QString(), parent);
    label->setObjectName(QStringLiteral("message"));
    label->setWordWrap(true);
    label->setVisible(false);
    return label;
}

void setMessage(QLabel *label, const QString &text, bool isError)
{
    QPalette palette = label->palette();
    palette.setColor(QPalette::WindowText,
                     isError ? QColor(176, 0, 32) : QApplication::palette().color(QPalette::WindowText));
    label->setPalette(palette);
    label->setText(text);
    label->setVisible(!text.isEmpty());
}

namespace {

void showBox(QWidget *parent, QMessageBox::Icon icon, const QString &message)
{
    QMessageBox box(icon, QApplication::applicationDisplayName(), message, QMessageBox::Ok, parent);
    box.setTextFormat(Qt::PlainText);
    box.exec();
}

} // namespace

void showError(QWidget *parent, const QString &message)
{
    showBox(parent, QMessageBox::Warning, message);
}

void showInfo(QWidget *parent, const QString &message)
{
    showBox(parent, QMessageBox::Information, message);
}

bool confirm(QWidget *parent, const QString &question)
{
    QMessageBox box(QMessageBox::Question, QApplication::applicationDisplayName(), question,
                    QMessageBox::Yes | QMessageBox::No, parent);
    box.setTextFormat(Qt::PlainText);
    box.setDefaultButton(QMessageBox::No);
    return box.exec() == QMessageBox::Yes;
}

QLineEdit *passwordEdit(QWidget *parent)
{
    QLineEdit *edit = new QLineEdit(parent);
    edit->setEchoMode(QLineEdit::Password);
    edit->setMaxLength(256);
    return edit;
}

QFont codeFont()
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSizeF(QApplication::font().pointSizeF() * 1.1);
    return font;
}

void prepareDialog(QDialog *dialog)
{
    dialog->setWindowFlags(dialog->windowFlags() & ~Qt::WindowContextHelpButtonHint);
}

QString formatWait(int seconds)
{
    const int s = qMax(0, seconds);
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

BusyCursor::BusyCursor()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
}

BusyCursor::~BusyCursor()
{
    QApplication::restoreOverrideCursor();
}

} // namespace ui
} // namespace rm
