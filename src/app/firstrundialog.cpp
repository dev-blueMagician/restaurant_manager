#include "firstrundialog.h"
#include "texts.h"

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

    QGroupBox *currencyBox = new QGroupBox(T("firstrundialog.home_currency"));
    QFormLayout *currencyForm = new QFormLayout(currencyBox);
    m_currency = new QComboBox;
    m_currency->setObjectName(QStringLiteral("currency"));
    for (const Currency &c : m_currencies)
        m_currency->addItem(QStringLiteral("%1 - %2 (%3)").arg(c.code, c.name, c.symbol));
    m_currency->addItem(T("firstrundialog.other_currency_enter_it_below"));
    currencyForm->addRow(T("firstrundialog.currency"), m_currency);
    m_code = new QLineEdit;
    m_code->setObjectName(QStringLiteral("currencyCode"));
    m_code->setMaxLength(3);
    currencyForm->addRow(T("firstrundialog.code"), m_code);
    m_currencyName = new QLineEdit;
    m_currencyName->setObjectName(QStringLiteral("currencyName"));
    m_currencyName->setMaxLength(60);
    currencyForm->addRow(T("firstrundialog.name"), m_currencyName);
    m_symbol = new QLineEdit;
    m_symbol->setObjectName(QStringLiteral("currencySymbol"));
    m_symbol->setMaxLength(8);
    currencyForm->addRow(T("firstrundialog.symbol"), m_symbol);
    m_decimals = new QSpinBox;
    m_decimals->setObjectName(QStringLiteral("currencyDecimals"));
    m_decimals->setRange(0, 3);
    currencyForm->addRow(T("firstrundialog.decimal_places"), m_decimals);
    QLabel *currencyNote = ui::plainLabel(T("firstrundialog.totals_and_reports_are_in"));
    currencyNote->setWordWrap(true);
    currencyForm->addRow(currencyNote);
    layout->addWidget(currencyBox);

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
