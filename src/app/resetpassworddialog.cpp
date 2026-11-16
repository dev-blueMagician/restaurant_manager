#include "resetpassworddialog.h"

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

ResetPasswordDialog::ResetPasswordDialog(Services &services, const QString &machineCode, const QByteArray &publicKey,
                                         QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_machineCode(machineCode)
    , m_publicKey(publicKey)
{
    ui::prepareDialog(this);
    setWindowTitle(tr("Forgotten password"));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(ui::headingLabel(tr("Reset the password")));
    QLabel *steps = ui::plainLabel(tr("1. Send the request code below to your vendor. They will check who you are "
                                      "before they reply.\n"
                                      "2. Paste the reset code they send back.\n"
                                      "3. Choose a new password."));
    steps->setWordWrap(true);
    layout->addWidget(steps);

    QFormLayout *form = new QFormLayout;
    m_request = new QLineEdit;
    m_request->setObjectName(QStringLiteral("requestCode"));
    m_request->setReadOnly(true);
    m_request->setFont(ui::codeFont());
    QPushButton *copyButton = new QPushButton(tr("&Copy"));
    QPushButton *newButton = new QPushButton(tr("&New request"));
    QHBoxLayout *requestRow = new QHBoxLayout;
    requestRow->addWidget(m_request, 1);
    requestRow->addWidget(copyButton);
    requestRow->addWidget(newButton);
    form->addRow(tr("Request code:"), requestRow);

    m_code = new QPlainTextEdit;
    m_code->setObjectName(QStringLiteral("resetCode"));
    m_code->setFont(ui::codeFont());
    m_code->setTabChangesFocus(true);
    m_code->setFixedHeight(m_code->fontMetrics().lineSpacing() * 4 + 12);
    form->addRow(tr("&Reset code:"), m_code);

    m_password = ui::passwordEdit();
    m_password->setObjectName(QStringLiteral("password"));
    form->addRow(tr("New &password:"), m_password);
    m_again = ui::passwordEdit();
    m_again->setObjectName(QStringLiteral("passwordAgain"));
    form->addRow(tr("Password &again:"), m_again);
    layout->addLayout(form);

    QLabel *note = ui::plainLabel(tr("A reset code works only on this PC and only once. Making a new request stops "
                                     "the code for the old one from working."));
    note->setWordWrap(true);
    layout->addWidget(note);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    QPushButton *resetButton = buttons->addButton(tr("&Set new password"), QDialogButtonBox::AcceptRole);
    resetButton->setObjectName(QStringLiteral("reset"));
    resetButton->setDefault(true);
    buttons->addButton(QDialogButtonBox::Cancel);
    layout->addWidget(buttons);

    connect(copyButton, &QPushButton::clicked, this, &ResetPasswordDialog::copyRequest);
    connect(newButton, &QPushButton::clicked, this, &ResetPasswordDialog::newRequest);
    connect(buttons, &QDialogButtonBox::accepted, this, &ResetPasswordDialog::reset);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    if (publicKey.isEmpty())
        ui::setMessage(m_message, tr("This copy of Restaurant Manager was built without the vendor's public key, so "
                                     "reset codes can't be checked."));

    try {
        QString request = services.account().pendingResetRequest(machineCode);
        if (request.isEmpty())
            request = services.account().newResetRequest(machineCode);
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
    if (!ui::confirm(this, tr("Make a new request? A reset code for the current request will stop working.")))
        return;
    try {
        showRequest(m_services.account().newResetRequest(m_machineCode));
        m_code->clear();
        ui::setMessage(m_message, tr("New request made. Send the new code to your vendor."), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void ResetPasswordDialog::reset()
{
    try {
        ui::BusyCursor busy;
        m_services.account().resetPassword(m_machineCode, m_publicKey, m_code->toPlainText(), m_password->text(),
                                           m_again->text());
        m_username = m_services.account().username();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

} // namespace rm
