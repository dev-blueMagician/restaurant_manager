#include "firstrundialog.h"
#include "texts.h"

#include "account.h"
#include "currencies.h"
#include "error.h"
#include "services.h"
#include "uihelpers.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace rm {

FirstRunDialog::FirstRunDialog(Services &services, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
{
    ui::prepareDialog(this);
    setWindowTitle(T("firstrundialog.set_up_restaurant_manager"));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(ui::brandBanner());
    layout->addWidget(ui::headingLabel(T("firstrundialog.welcome")));
    QLabel *intro = ui::plainLabel(T("firstrundialog.enter_your_restaurant_s_details"));
    intro->setWordWrap(true);
    layout->addWidget(intro);

    QFormLayout *restaurantForm = new QFormLayout;
    m_restaurant = new QLineEdit;
    m_restaurant->setObjectName(QStringLiteral("restaurantName"));
    m_restaurant->setMaxLength(100);
    restaurantForm->addRow(T("firstrundialog.restaurant_name"), m_restaurant);
    layout->addLayout(restaurantForm);

    QGroupBox *accountBox = new QGroupBox(T("firstrundialog.manager_account"));
    QFormLayout *accountForm = new QFormLayout(accountBox);
    m_username = new QLineEdit;
    m_username->setObjectName(QStringLiteral("username"));
    m_username->setMaxLength(64);
    accountForm->addRow(T("firstrundialog.username"), m_username);
    m_password = ui::passwordEdit();
    m_password->setObjectName(QStringLiteral("password"));
    accountForm->addRow(T("firstrundialog.password"), m_password);
    m_again = ui::passwordEdit();
    m_again->setObjectName(QStringLiteral("passwordAgain"));
    accountForm->addRow(T("firstrundialog.password_again"), m_again);
    QLabel *passwordNote = ui::plainLabel(T("firstrundialog.at_least_characters_and_not")
                                              .arg(AccountService::kMinPasswordLength));
    accountForm->addRow(passwordNote);
    layout->addWidget(accountBox);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    QPushButton *createButton = buttons->addButton(T("firstrundialog.create_account"), QDialogButtonBox::AcceptRole);
    createButton->setObjectName(QStringLiteral("create"));
    createButton->setDefault(true);
    buttons->addButton(T("firstrundialog.quit"), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &FirstRunDialog::create);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    m_restaurant->setFocus();
    resize(520, sizeHint().height());
}

void FirstRunDialog::create()
{
    AccountService::NewAccount account;
    account.restaurantName = m_restaurant->text();
    // The three fixed currencies (2026-12-10): the home currency, 内货, counts in whole units like the New Taiwan
    // dollar it is kept as; 外货1 and 外货2 are added with it.
    account.homeCurrency = commonCurrencies().first();
    account.username = m_username->text();
    account.password = m_password->text();
    account.passwordAgain = m_again->text();
    try {
        ui::BusyCursor busy;
        m_services.account().createAccount(account);
        m_services.currencies().ensureFixedCurrencies();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

} // namespace rm
