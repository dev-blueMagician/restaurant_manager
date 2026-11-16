#include "firstrundialog.h"

#include "account.h"
#include "currencies.h"
#include "error.h"
#include "services.h"
#include "uihelpers.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace rm {

FirstRunDialog::FirstRunDialog(Services &services, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_currencies(commonCurrencies())
{
    ui::prepareDialog(this);
    setWindowTitle(tr("Set up Restaurant Manager"));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(ui::headingLabel(tr("Welcome")));
    QLabel *intro = ui::plainLabel(tr("Enter your restaurant's details, then choose the manager's username and "
                                      "password. There is no default password, so keep this one safe."));
    intro->setWordWrap(true);
    layout->addWidget(intro);

    QFormLayout *restaurantForm = new QFormLayout;
    m_restaurant = new QLineEdit;
    m_restaurant->setObjectName(QStringLiteral("restaurantName"));
    m_restaurant->setMaxLength(100);
    restaurantForm->addRow(tr("&Restaurant name:"), m_restaurant);
    layout->addLayout(restaurantForm);

    QGroupBox *currencyBox = new QGroupBox(tr("Home currency"));
    QFormLayout *currencyForm = new QFormLayout(currencyBox);
    m_currency = new QComboBox;
    m_currency->setObjectName(QStringLiteral("currency"));
    for (const Currency &c : m_currencies)
        m_currency->addItem(QStringLiteral("%1 - %2 (%3)").arg(c.code, c.name, c.symbol));
    m_currency->addItem(tr("Other currency (enter it below)"));
    currencyForm->addRow(tr("&Currency:"), m_currency);
    m_code = new QLineEdit;
    m_code->setObjectName(QStringLiteral("currencyCode"));
    m_code->setMaxLength(3);
    currencyForm->addRow(tr("C&ode:"), m_code);
    m_currencyName = new QLineEdit;
    m_currencyName->setObjectName(QStringLiteral("currencyName"));
    m_currencyName->setMaxLength(60);
    currencyForm->addRow(tr("&Name:"), m_currencyName);
    m_symbol = new QLineEdit;
    m_symbol->setObjectName(QStringLiteral("currencySymbol"));
    m_symbol->setMaxLength(8);
    currencyForm->addRow(tr("S&ymbol:"), m_symbol);
    m_decimals = new QSpinBox;
    m_decimals->setObjectName(QStringLiteral("currencyDecimals"));
    m_decimals->setRange(0, 3);
    currencyForm->addRow(tr("&Decimal places:"), m_decimals);
    QLabel *currencyNote = ui::plainLabel(tr("Totals and reports are in this currency. It can't be changed once "
                                             "money has been recorded."));
    currencyNote->setWordWrap(true);
    currencyForm->addRow(currencyNote);
    layout->addWidget(currencyBox);

    QGroupBox *accountBox = new QGroupBox(tr("Manager account"));
    QFormLayout *accountForm = new QFormLayout(accountBox);
    m_username = new QLineEdit;
    m_username->setObjectName(QStringLiteral("username"));
    m_username->setMaxLength(64);
    accountForm->addRow(tr("&Username:"), m_username);
    m_password = ui::passwordEdit();
    m_password->setObjectName(QStringLiteral("password"));
    accountForm->addRow(tr("&Password:"), m_password);
    m_again = ui::passwordEdit();
    m_again->setObjectName(QStringLiteral("passwordAgain"));
    accountForm->addRow(tr("Password &again:"), m_again);
    QLabel *passwordNote = ui::plainLabel(tr("At least %1 characters, and not the same as the username.")
                                              .arg(AccountService::kMinPasswordLength));
    accountForm->addRow(passwordNote);
    layout->addWidget(accountBox);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    QPushButton *createButton = buttons->addButton(tr("&Create account"), QDialogButtonBox::AcceptRole);
    createButton->setObjectName(QStringLiteral("create"));
    createButton->setDefault(true);
    buttons->addButton(tr("&Quit"), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);

    connect(m_currency, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &FirstRunDialog::currencyChosen);
    connect(buttons, &QDialogButtonBox::accepted, this, &FirstRunDialog::create);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    // Start with the currency of the PC's region if it is in the list.
    const QString localCode = QLocale::system().currencySymbol(QLocale::CurrencyIsoCode);
    int start = 0;
    for (int i = 0; i < m_currencies.size(); ++i) {
        if (m_currencies.at(i).code == localCode)
            start = i;
    }
    m_currency->setCurrentIndex(start);
    currencyChosen(start);

    m_restaurant->setFocus();
    resize(520, sizeHint().height());
}

void FirstRunDialog::currencyChosen(int index)
{
    if (index >= 0 && index < m_currencies.size()) {
        const Currency &c = m_currencies.at(index);
        m_code->setText(c.code);
        m_currencyName->setText(c.name);
        m_symbol->setText(c.symbol);
        m_decimals->setValue(c.decimals);
    } else {
        m_code->clear();
        m_currencyName->clear();
        m_symbol->clear();
        m_decimals->setValue(2);
        m_code->setFocus();
    }
}

void FirstRunDialog::create()
{
    AccountService::NewAccount account;
    account.restaurantName = m_restaurant->text();
    account.homeCurrency = Currency(m_code->text(), m_currencyName->text(), m_symbol->text(), m_decimals->value());
    account.username = m_username->text();
    account.password = m_password->text();
    account.passwordAgain = m_again->text();
    try {
        ui::BusyCursor busy;
        m_services.account().createAccount(account);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

} // namespace rm
