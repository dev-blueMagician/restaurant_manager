#include "signindialog.h"
#include "texts.h"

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
    setWindowTitle(T("signindialog.sign_in"));

    QVBoxLayout *layout = new QVBoxLayout(this);
    QString restaurant;
    try {
        restaurant = services.settings().restaurantName();
    } catch (const Error &) {
    }
    layout->addWidget(ui::headingLabel(restaurant.isEmpty() ? T("signindialog.restaurant_manager") : restaurant));

    QFormLayout *form = new QFormLayout;
    m_username = new QLineEdit;
    m_username->setObjectName(QStringLiteral("username"));
    m_username->setMaxLength(64);
    form->addRow(T("signindialog.username"), m_username);
    m_password = ui::passwordEdit();
    m_password->setObjectName(QStringLiteral("password"));
    form->addRow(T("signindialog.password"), m_password);
    layout->addLayout(form);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    m_signIn = buttons->addButton(T("signindialog.sign_in_2"), QDialogButtonBox::AcceptRole);
    m_signIn->setObjectName(QStringLiteral("signIn"));
    m_signIn->setDefault(true);
    QPushButton *forgot = buttons->addButton(T("signindialog.forgot_password"), QDialogButtonBox::ActionRole);
    forgot->setObjectName(QStringLiteral("forgotPassword"));
    buttons->addButton(T("signindialog.quit"), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &SignInDialog::signIn);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(forgot, &QPushButton::clicked, this, &SignInDialog::forgotPassword);

    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &SignInDialog::updateWait);
    connect(m_username, &QLineEdit::textChanged, this, &SignInDialog::updateWait);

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
        ui::setMessage(m_message, T("signindialog.username_or_password_is_wrong"));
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
        wait = m_services.account().secondsToWait(m_username->text());
    } catch (const Error &) {
    }

    if (wait > 0) {
        m_signIn->setEnabled(false);
        ui::setMessage(m_message, T("signindialog.too_many_wrong_tries_in")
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
    if (m_username->text().trimmed().isEmpty()) {
        ui::setMessage(m_message, T("signindialog.type_username_first"));
        m_username->setFocus();
        return;
    }
    ResetPasswordDialog dialog(m_services, m_username->text(), m_machineCode, m_publicKey, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_username->setText(dialog.username());
    m_password->clear();
    m_password->setFocus();
    m_showingWait = false;
    ui::setMessage(m_message,
                   T("signindialog.your_password_has_been_changed")
                       .arg(dialog.username()),
                   false);
    updateWait();
}

} // namespace rm
