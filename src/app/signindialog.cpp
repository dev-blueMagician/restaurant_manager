#include "signindialog.h"

#include "account.h"
#include "error.h"
#include "resetpassworddialog.h"
#include "services.h"
#include "uihelpers.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace rm {

SignInDialog::SignInDialog(Services &services, const QString &machineCode, const QByteArray &publicKey,
                           QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_machineCode(machineCode)
    , m_publicKey(publicKey)
    , m_showingWait(false)
{
    ui::prepareDialog(this);
    setWindowTitle(tr("Sign in"));

    QVBoxLayout *layout = new QVBoxLayout(this);
    QString restaurant;
    try {
        restaurant = services.settings().restaurantName();
    } catch (const Error &) {
    }
    layout->addWidget(ui::headingLabel(restaurant.isEmpty() ? tr("Restaurant Manager") : restaurant));

    QFormLayout *form = new QFormLayout;
    m_username = new QLineEdit;
    m_username->setObjectName(QStringLiteral("username"));
    m_username->setMaxLength(64);
    form->addRow(tr("&Username:"), m_username);
    m_password = ui::passwordEdit();
    m_password->setObjectName(QStringLiteral("password"));
    form->addRow(tr("&Password:"), m_password);
    layout->addLayout(form);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    m_signIn = buttons->addButton(tr("&Sign in"), QDialogButtonBox::AcceptRole);
    m_signIn->setObjectName(QStringLiteral("signIn"));
    m_signIn->setDefault(true);
    QPushButton *forgot = buttons->addButton(tr("&Forgot password..."), QDialogButtonBox::ActionRole);
    forgot->setObjectName(QStringLiteral("forgotPassword"));
    buttons->addButton(tr("&Quit"), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &SignInDialog::signIn);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(forgot, &QPushButton::clicked, this, &SignInDialog::forgotPassword);

    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &SignInDialog::updateWait);

    m_username->setFocus();
    resize(420, sizeHint().height());
    updateWait();
}

void SignInDialog::signIn()
{
    int wait = 0;
    AccountService::Result result = AccountService::Result::Wrong;
    try {
        ui::BusyCursor busy;
        result = m_services.account().signIn(m_username->text(), m_password->text(), &wait);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }

    switch (result) {
    case AccountService::Result::Ok:
        accept();
        return;
    case AccountService::Result::Wrong:
        m_password->clear();
        m_password->setFocus();
        ui::setMessage(m_message, tr("The username or password is wrong."));
        m_showingWait = false;
        break;
    case AccountService::Result::MustWait:
        break;
    }
    updateWait();
}

void SignInDialog::updateWait()
{
    int wait = 0;
    try {
        wait = m_services.account().secondsToWait();
    } catch (const Error &) {
    }

    if (wait > 0) {
        m_signIn->setEnabled(false);
        ui::setMessage(m_message, tr("Too many wrong tries in a row. You can try again in %1.")
                                      .arg(ui::formatWait(wait)));
        m_showingWait = true;
        if (!m_timer.isActive())
            m_timer.start();
        return;
    }
    m_timer.stop();
    m_signIn->setEnabled(true);
    if (m_showingWait) {
        ui::setMessage(m_message, QString());
        m_showingWait = false;
    }
}

void SignInDialog::forgotPassword()
{
    ResetPasswordDialog dialog(m_services, m_machineCode, m_publicKey, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_username->setText(dialog.username());
    m_password->clear();
    m_password->setFocus();
    m_showingWait = false;
    ui::setMessage(m_message,
                   tr("Your password has been changed. Your username is %1. Sign in with the new password.")
                       .arg(dialog.username()),
                   false);
    updateWait();
}

} // namespace rm
