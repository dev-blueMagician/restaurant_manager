#include "accountdialogs.h"
#include "texts.h"

#include "account.h"
#include "error.h"
#include "uihelpers.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace rm {

namespace {

QDialogButtonBox *saveCancelButtons(QDialog *dialog)
{
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("save"));
    buttons->button(QDialogButtonBox::Save)->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

} // namespace

ChangePasswordDialog::ChangePasswordDialog(AccountService &account, QWidget *parent)
    : QDialog(parent)
    , m_account(account)
{
    ui::prepareDialog(this);
    setWindowTitle(T("accountdialogs.change_password"));

    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_current = ui::passwordEdit();
    m_current->setObjectName(QStringLiteral("currentPassword"));
    form->addRow(T("accountdialogs.current_password"), m_current);
    m_password = ui::passwordEdit();
    m_password->setObjectName(QStringLiteral("password"));
    form->addRow(T("accountdialogs.new_password"), m_password);
    m_again = ui::passwordEdit();
    m_again->setObjectName(QStringLiteral("passwordAgain"));
    form->addRow(T("accountdialogs.new_password_again"), m_again);
    layout->addLayout(form);
    layout->addWidget(ui::plainLabel(T("accountdialogs.at_least_characters_and_not")
                                         .arg(AccountService::kMinPasswordLength)));

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = saveCancelButtons(this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ChangePasswordDialog::save);
    layout->addWidget(buttons);
    resize(420, sizeHint().height());
}

void ChangePasswordDialog::save()
{
    try {
        ui::BusyCursor busy;
        m_account.changePassword(m_current->text(), m_password->text(), m_again->text());
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

ChangeUsernameDialog::ChangeUsernameDialog(AccountService &account, QWidget *parent)
    : QDialog(parent)
    , m_account(account)
{
    ui::prepareDialog(this);
    setWindowTitle(T("accountdialogs.change_username"));

    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_username = new QLineEdit;
    m_username->setObjectName(QStringLiteral("username"));
    m_username->setMaxLength(64);
    try {
        m_username->setText(account.username());
    } catch (const Error &) {
    }
    form->addRow(T("accountdialogs.new_username"), m_username);
    m_password = ui::passwordEdit();
    m_password->setObjectName(QStringLiteral("password"));
    form->addRow(T("accountdialogs.password"), m_password);
    layout->addLayout(form);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = saveCancelButtons(this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ChangeUsernameDialog::save);
    layout->addWidget(buttons);
    m_username->selectAll();
    resize(420, sizeHint().height());
}

void ChangeUsernameDialog::save()
{
    try {
        ui::BusyCursor busy;
        m_account.changeUsername(m_password->text(), m_username->text());
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

} // namespace rm
