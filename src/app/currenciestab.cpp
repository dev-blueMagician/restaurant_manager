#include "currenciestab.h"
#include "texts.h"

#include "clock.h"
#include "currencies.h"
#include "error.h"
#include "services.h"
#include "uihelpers.h"

#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {

CurrencyDialog::CurrencyDialog(Services &services, const QString &code, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_code(code)
{
    ui::prepareDialog(this);
    setWindowTitle(code.isEmpty() ? T("currenciestab.add_currency") : T("currenciestab.edit").arg(code));

    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_codeEdit = new QLineEdit;
    m_codeEdit->setObjectName(QStringLiteral("code"));
    m_codeEdit->setMaxLength(3);
    form->addRow(T("currenciestab.code"), m_codeEdit);
    m_name = new QLineEdit;
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setMaxLength(60);
    form->addRow(T("currenciestab.name"), m_name);
    m_symbol = new QLineEdit;
    m_symbol->setObjectName(QStringLiteral("symbol"));
    m_symbol->setMaxLength(8);
    form->addRow(T("currenciestab.symbol"), m_symbol);
    m_decimals = new QSpinBox;
    m_decimals->setObjectName(QStringLiteral("decimals"));
    m_decimals->setRange(0, 3);
    m_decimals->setValue(2);
    form->addRow(T("currenciestab.decimal_places"), m_decimals);
    layout->addLayout(form);

    if (!code.isEmpty()) {
        const Currency current = services.currencies().find(code);
        m_codeEdit->setText(current.code);
        m_name->setText(current.name);
        m_symbol->setText(current.symbol);
        m_decimals->setValue(current.decimals);
        const bool isHome = services.currencies().home().code == current.code;
        const bool canChange = services.currencies().canChangeCodeAndDecimals(current.code);
        m_codeEdit->setReadOnly(!(isHome && canChange));
        m_decimals->setEnabled(canChange);
        if (!canChange) {
            QLabel *note = ui::hintLabel(isHome ? T("currenciestab.code_and_decimal_places_of")
                                                 : T("currenciestab.decimal_places_are_fixed_once"));
            note->setWordWrap(true);
            layout->addWidget(note);
        }
    }

    m_message = ui::messageLabel();
    layout->addWidget(m_message);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("save"));
    connect(buttons, &QDialogButtonBox::accepted, this, &CurrencyDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    resize(380, sizeHint().height());
}

void CurrencyDialog::save()
{
    const Currency currency(m_codeEdit->text(), m_name->text(), m_symbol->text(), m_decimals->value());
    try {
        if (m_code.isEmpty())
            m_services.currencies().add(currency);
        else
            m_services.currencies().update(m_code, currency);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

CurrenciesTab::CurrenciesTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("currenciesTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);

    QLabel *intro = ui::plainLabel(T("currenciestab.each_amount_is_recorded_in"));
    intro->setWordWrap(true);
    layout->addWidget(intro);

    // FR-M1: the second currency, in which every amount is also shown.
    QHBoxLayout *secondRow = new QHBoxLayout;
    m_second = new QComboBox;
    m_second->setObjectName(QStringLiteral("secondCurrency"));
    QLabel *secondLabel = new QLabel(T("currenciestab.second_currency"));
    secondLabel->setBuddy(m_second);
    QPushButton *saveSecond = new QPushButton(T("currenciestab.save_second"));
    saveSecond->setObjectName(QStringLiteral("saveSecond"));
    secondRow->addWidget(secondLabel);
    secondRow->addWidget(m_second);
    secondRow->addWidget(saveSecond);
    secondRow->addStretch(1);
    layout->addLayout(secondRow);
    m_secondInfo = ui::hintLabel(QString());
    m_secondInfo->setObjectName(QStringLiteral("secondInfo"));
    layout->addWidget(m_secondInfo);
    connect(saveSecond, &QPushButton::clicked, this, &CurrenciesTab::saveSecond);

    m_currencies = ui::tableView();
    m_currencies->setObjectName(QStringLiteral("currenciesTable"));
    m_currencyModel = new QStandardItemModel(this);
    m_currencyModel->setHorizontalHeaderLabels(QStringList() << T("currenciestab.code_2") << T("currenciestab.name_2") << T("currenciestab.symbol_2")
                                                             << T("currenciestab.decimals") << T("currenciestab.status") << T("currenciestab.latest_rate"));
    m_currencies->setModel(m_currencyModel);
    layout->addWidget(m_currencies, 2);

    QHBoxLayout *currencyButtons = new QHBoxLayout;
    QPushButton *add = new QPushButton(T("currenciestab.add_currency_2"));
    add->setObjectName(QStringLiteral("addCurrency"));
    QPushButton *edit = new QPushButton(T("currenciestab.edit_2"));
    edit->setObjectName(QStringLiteral("editCurrency"));
    m_toggle = new QPushButton(T("currenciestab.deactivate"));
    m_toggle->setObjectName(QStringLiteral("toggleCurrency"));
    currencyButtons->addWidget(add);
    currencyButtons->addWidget(edit);
    currencyButtons->addWidget(m_toggle);
    currencyButtons->addStretch(1);
    layout->addLayout(currencyButtons);

    QGroupBox *ratesBox = new QGroupBox(T("currenciestab.exchange_rates"));
    QVBoxLayout *ratesLayout = new QVBoxLayout(ratesBox);
    m_ratesTitle = ui::plainLabel();
    ratesLayout->addWidget(m_ratesTitle);
    m_rates = ui::tableView();
    m_rates->setObjectName(QStringLiteral("ratesTable"));
    m_rateModel = new QStandardItemModel(this);
    m_rateModel->setHorizontalHeaderLabels(QStringList() << T("currenciestab.date") << T("currenciestab.rate"));
    m_rates->setModel(m_rateModel);
    ratesLayout->addWidget(m_rates);
    QHBoxLayout *rateForm = new QHBoxLayout;
    m_rateDate = ui::dateEdit(localToday(services.clock()));
    m_rateDate->setObjectName(QStringLiteral("rateDate"));
    m_rate = new QLineEdit;
    m_rate->setObjectName(QStringLiteral("rate"));
    m_rate->setPlaceholderText(T("currenciestab.for_example_32_45"));
    m_saveRate = new QPushButton(T("currenciestab.save_rate"));
    m_saveRate->setObjectName(QStringLiteral("saveRate"));
    m_deleteRate = new QPushButton(T("currenciestab.delete_rate"));
    m_deleteRate->setObjectName(QStringLiteral("deleteRate"));
    QLabel *dateLabel = new QLabel(T("currenciestab.date_2"));
    dateLabel->setBuddy(m_rateDate);
    QLabel *rateLabel = new QLabel(T("currenciestab.rate_2"));
    rateLabel->setBuddy(m_rate);
    rateForm->addWidget(dateLabel);
    rateForm->addWidget(m_rateDate);
    rateForm->addWidget(rateLabel);
    rateForm->addWidget(m_rate, 1);
    rateForm->addWidget(m_saveRate);
    rateForm->addWidget(m_deleteRate);
    ratesLayout->addLayout(rateForm);
    layout->addWidget(ratesBox, 3);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(add, &QPushButton::clicked, this, &CurrenciesTab::addCurrency);
    connect(edit, &QPushButton::clicked, this, &CurrenciesTab::editCurrency);
    connect(m_currencies, &QTableView::activated, this, &CurrenciesTab::editCurrency);
    connect(m_toggle, &QPushButton::clicked, this, &CurrenciesTab::toggleActive);
    connect(m_currencies->selectionModel(), &QItemSelectionModel::selectionChanged, this, &CurrenciesTab::showRates);
    connect(m_saveRate, &QPushButton::clicked, this, &CurrenciesTab::saveRate);
    connect(m_rate, &QLineEdit::returnPressed, this, &CurrenciesTab::saveRate);
    connect(m_deleteRate, &QPushButton::clicked, this, &CurrenciesTab::deleteRate);

    refresh();
}

QString CurrenciesTab::selectedCode() const
{
    const QModelIndexList rows = m_currencies->selectionModel()->selectedRows();
    if (rows.isEmpty())
        return QString();
    return m_currencyModel->item(rows.first().row(), 0)->text();
}

void CurrenciesTab::refresh()
{
    const QString keep = selectedCode();
    m_currencyModel->removeRows(0, m_currencyModel->rowCount());
    try {
        for (const CurrencyInfo &info : m_services.currencies().list(true)) {
            QString status = info.home ? T("currenciestab.home_currency") : (info.active ? T("currenciestab.active") : T("currenciestab.inactive"));
            QString latest;
            if (info.hasRate)
                latest = T("currenciestab.on")
                             .arg(m_services.currencies().describeRate(info.currency.code, info.latestRate.rate),
                                  toDateText(info.latestRate.date));
            else if (!info.home)
                latest = T("currenciestab.no_rate_yet");
            m_currencyModel->appendRow(QList<QStandardItem *>()
                                       << ui::cell(info.currency.code) << ui::cell(info.currency.name)
                                       << ui::cell(info.currency.symbol)
                                       << ui::cell(QString::number(info.currency.decimals), true) << ui::cell(status)
                                       << ui::cell(latest));
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    try {
        const Currency home = m_services.currencies().home();
        const Currency second = m_services.currencies().second();
        const QSignalBlocker blocker(m_second);
        m_second->clear();
        m_second->addItem(T("currenciestab.no_second"), QString());
        for (const CurrencyInfo &info : m_services.currencies().list(false)) {
            if (info.currency.code != home.code)
                m_second->addItem(QStringLiteral("%1 - %2").arg(info.currency.code, info.currency.name), info.currency.code);
        }
        ui::selectData(m_second, second.code);
        m_second->setEnabled(m_services.currencies().canChangeSecond());
        m_secondInfo->setText(!second.isValid() ? T("currenciestab.second_none_info")
                                                : m_services.currencies().canChangeSecond()
                                                    ? T("currenciestab.second_info").arg(second.code)
                                                    : T("currenciestab.second_fixed_info").arg(second.code));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_currencies->resizeColumnsToContents();
    int row = 0;
    for (int r = 0; r < m_currencyModel->rowCount(); ++r) {
        if (m_currencyModel->item(r, 0)->text() == keep)
            row = r;
    }
    if (m_currencyModel->rowCount() > 0)
        m_currencies->selectRow(row);
    showRates();
}

void CurrenciesTab::showRates()
{
    m_rateModel->removeRows(0, m_rateModel->rowCount());
    const QString code = selectedCode();
    bool foreign = false;
    try {
        const QString home = m_services.currencies().home().code;
        foreign = !code.isEmpty() && code != home;
        if (code.isEmpty())
            m_ratesTitle->setText(QString());
        else if (!foreign)
            m_ratesTitle->setText(T("currenciestab.is_home_currency_so_it").arg(code));
        else
            m_ratesTitle->setText(T("currenciestab.how_many_one_is_worth")
                                      .arg(home, code));
        if (foreign) {
            for (const ExchangeRate &rate : m_services.currencies().rates(code)) {
                m_rateModel->appendRow(QList<QStandardItem *>()
                                       << ui::cell(toDateText(rate.date), false, rate.id)
                                       << ui::cell(m_services.currencies().describeRate(code, rate.rate)));
            }
        }
        const bool isHome = !code.isEmpty() && !foreign;
        m_toggle->setEnabled(!code.isEmpty() && !isHome);
        bool active = true;
        for (const CurrencyInfo &info : m_services.currencies().list(true)) {
            if (info.currency.code == code)
                active = info.active;
        }
        m_toggle->setText(active ? T("currenciestab.deactivate") : T("currenciestab.activate"));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_rates->resizeColumnsToContents();
    m_rateDate->setEnabled(foreign);
    m_rate->setEnabled(foreign);
    m_saveRate->setEnabled(foreign);
    m_deleteRate->setEnabled(foreign && m_rateModel->rowCount() > 0);
}

void CurrenciesTab::addCurrency()
{
    CurrencyDialog dialog(m_services, QString(), this);
    if (dialog.exec() == QDialog::Accepted) {
        ui::setMessage(m_message, QString());
        refresh();
    }
}

void CurrenciesTab::editCurrency()
{
    const QString code = selectedCode();
    if (code.isEmpty())
        return;
    CurrencyDialog dialog(m_services, code, this);
    if (dialog.exec() == QDialog::Accepted) {
        ui::setMessage(m_message, QString());
        refresh();
    }
}

void CurrenciesTab::toggleActive()
{
    const QString code = selectedCode();
    if (code.isEmpty())
        return;
    try {
        bool active = true;
        for (const CurrencyInfo &info : m_services.currencies().list(true)) {
            if (info.currency.code == code)
                active = info.active;
        }
        m_services.currencies().setActive(code, !active);
        ui::setMessage(m_message, active ? T("currenciestab.deactivated_it_is_kept_for").arg(code)
                                         : T("currenciestab.activated").arg(code),
                       false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

void CurrenciesTab::saveRate()
{
    const QString code = selectedCode();
    qint64 rate = 0;
    if (!parseRate(m_rate->text(), &rate)) {
        ui::setMessage(m_message, T("currenciestab.enter_rate_as_number_above"));
        return;
    }
    try {
        m_services.currencies().saveRate(code, m_rateDate->date(), rate);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    m_rate->clear();
    ui::setMessage(m_message, T("currenciestab.rate_saved"), false);
    refresh();
}

void CurrenciesTab::deleteRate()
{
    const qint64 id = ui::selectedId(m_rates);
    if (id == 0) {
        ui::setMessage(m_message, T("currenciestab.choose_rate_to_delete"));
        return;
    }
    if (!ui::confirm(this, T("currenciestab.delete_this_rate_amounts_already")))
        return;
    try {
        m_services.currencies().deleteRate(id);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    ui::setMessage(m_message, T("currenciestab.rate_deleted"), false);
    refresh();
}

void CurrenciesTab::saveSecond()
{
    try {
        m_services.currencies().setSecond(m_second->currentData().toString());
        ui::setMessage(m_message, T("currenciestab.second_saved"), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

} // namespace rm
