#include "resetpassworddialog.h"
#include "texts.h"

#include "account.h"
#include "error.h"
#include "licence/machinecode.h"
#include "services.h"
#include "uihelpers.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace rm {

ResetPasswordDialog::ResetPasswordDialog(Services &services, const QString &username, const QString &machineCode,
                                         const QByteArray &publicKey, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_machineCode(machineCode)
    , m_publicKey(publicKey)
    , m_username(username.trimmed())
{
    ui::prepareDialog(this);
    setWindowTitle(T("resetpassworddialog.forgotten_password"));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(ui::headingLabel(T("resetpassworddialog.reset_password")));
    QLabel *steps = ui::plainLabel(T("resetpassworddialog.1_send_request_code_below"));
    steps->setWordWrap(true);
    layout->addWidget(steps);

    QFormLayout *form = new QFormLayout;
    m_request = new QLineEdit;
    m_request->setObjectName(QStringLiteral("requestCode"));
    m_request->setReadOnly(true);
    m_request->setFont(ui::codeFont());
    QPushButton *copyButton = new QPushButton(T("resetpassworddialog.copy"));
    QPushButton *newButton = new QPushButton(T("resetpassworddialog.new_request"));
    QHBoxLayout *requestRow = new QHBoxLayout;
    requestRow->addWidget(m_request, 1);
    requestRow->addWidget(copyButton);
    requestRow->addWidget(newButton);
    form->addRow(T("resetpassworddialog.request_code"), requestRow);

    m_code = new QPlainTextEdit;
    m_code->setObjectName(QStringLiteral("resetCode"));
    m_code->setFont(ui::codeFont());
    m_code->setTabChangesFocus(true);
    m_code->setFixedHeight(m_code->fontMetrics().lineSpacing() * 4 + 12);
    form->addRow(T("resetpassworddialog.reset_code"), m_code);

    m_password = ui::passwordEdit();
    m_password->setObjectName(QStringLiteral("password"));
    form->addRow(T("resetpassworddialog.new_password"), m_password);
    m_again = ui::passwordEdit();
    m_again->setObjectName(QStringLiteral("passwordAgain"));
    form->addRow(T("resetpassworddialog.password_again"), m_again);
    layout->addLayout(form);

    QLabel *note = ui::hintLabel(T("resetpassworddialog.reset_code_works_only_on"));
    note->setWordWrap(true);
    layout->addWidget(note);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    QPushButton *resetButton = buttons->addButton(T("resetpassworddialog.set_new_password"), QDialogButtonBox::AcceptRole);
    resetButton->setObjectName(QStringLiteral("reset"));
    resetButton->setDefault(true);
    buttons->addButton(QDialogButtonBox::Cancel);
    layout->addWidget(buttons);

    connect(copyButton, &QPushButton::clicked, this, &ResetPasswordDialog::copyRequest);
    connect(newButton, &QPushButton::clicked, this, &ResetPasswordDialog::newRequest);
    connect(buttons, &QDialogButtonBox::accepted, this, &ResetPasswordDialog::reset);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    if (publicKey.isEmpty())
        ui::setMessage(m_message, T("resetpassworddialog.this_copy_of_restaurant_manager"));

    try {
        QString request = services.account().pendingResetRequest(m_username, machineCode);
        if (request.isEmpty())
            request = services.account().newResetRequest(m_username, machineCode);
        showRequest(request);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }

    m_code->setFocus();
    resize(640, sizeHint().height());
}

void ResetPasswordDialog::showRequest(const QString &request)
{
    m_requestText = groupCode(request, 5);
    m_request->setText(m_requestText);
}

void ResetPasswordDialog::copyRequest()
{
    QApplication::clipboard()->setText(m_requestText);
}

void ResetPasswordDialog::newRequest()
{
    if (!ui::confirm(this, T("resetpassworddialog.make_new_request_reset_code")))
        return;
    try {
        showRequest(m_services.account().newResetRequest(m_username, m_machineCode));
        m_code->clear();
        ui::setMessage(m_message, T("resetpassworddialog.new_request_made_send_new"), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void ResetPasswordDialog::reset()
{
    try {
        ui::BusyCursor busy;
        m_services.account().resetPassword(m_username, m_machineCode, m_publicKey, m_code->toPlainText(),
                                           m_password->text(), m_again->text());
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

} // namespace rm
