#include "currenciestab.h"
#include "texts.h"

#include "clock.h"
#include "currencies.h"
#include "currencyui.h"
#include "error.h"
#include "services.h"
#include "uihelpers.h"

#include <QDateEdit>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardItemModel>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {

namespace {

const char *const kSuffix[3] = { "A", "B", "C" };

QString named(const char *name, int place)
{
    return QLatin1String(name) + QLatin1String(kSuffix[place]);
}

} // namespace

CurrenciesTab::CurrenciesTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("currenciesTab"));
    QVBoxLayout *layout = new QVBoxLayout(ui::scrollingContent(this));

    // The three currencies: only their names and symbols can change.
    QGroupBox *currencies = new QGroupBox(T("currenciestab.currencies"));
    QGridLayout *grid = new QGridLayout(currencies);
    grid->addWidget(ui::plainLabel(T("currenciestab.name_2")), 0, 1);
    grid->addWidget(ui::plainLabel(T("currenciestab.symbol_2")), 0, 2);
    for (int i = 0; i < 3; ++i) {
        QLabel *swatch = new QLabel;
        swatch->setProperty("swatch", QString(QLatin1Char('a' + i)));
        grid->addWidget(swatch, i + 1, 0);
        m_name[i] = new QLineEdit;
        m_name[i]->setObjectName(named("name", i));
        m_name[i]->setMaxLength(60);
        m_name[i]->setMaximumWidth(260);
        ui::setCurrencyPlace(m_name[i], i);
        grid->addWidget(m_name[i], i + 1, 1);
        m_symbol[i] = new QLineEdit;
        m_symbol[i]->setObjectName(named("symbol", i));
        m_symbol[i]->setMaxLength(8);
        m_symbol[i]->setMaximumWidth(120);
        ui::setCurrencyPlace(m_symbol[i], i);
        grid->addWidget(m_symbol[i], i + 1, 2);
    }
    QPushButton *save = new QPushButton(T("currenciestab.save_currencies"));
    save->setObjectName(QStringLiteral("saveCurrencies"));
    grid->addWidget(save, 4, 1, Qt::AlignLeft);
    // Beside the boxes, where it costs no height in a small window.
    QLabel *hint = ui::hintLabel(T("currenciestab.fixed_hint"));
    hint->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    grid->addWidget(hint, 1, 3, 4, 1);
    grid->setColumnMinimumWidth(3, 200);
    grid->setColumnStretch(3, 1);
    grid->setHorizontalSpacing(12);
    layout->addWidget(currencies);

    QHBoxLayout *rates = new QHBoxLayout;
    rates->addWidget(buildRates(1));
    rates->addWidget(buildRates(2));
    layout->addLayout(rates, 1);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(save, &QPushButton::clicked, this, &CurrenciesTab::save);
    refresh();
}

QWidget *CurrenciesTab::buildRates(int place)
{
    RatesPanel &p = m_rates[place];
    p.box = new QGroupBox;
    p.box->setObjectName(named("rates", place));
    ui::setCurrencyPlace(p.box, place);
    QGroupBox *box = p.box;
    QVBoxLayout *layout = new QVBoxLayout(box);
    p.hint = ui::hintLabel(QString());
    layout->addWidget(p.hint);
    p.table = ui::tableView();
    p.table->setObjectName(named("ratesTable", place));
    p.model = new QStandardItemModel(this);
    p.model->setHorizontalHeaderLabels(QStringList() << T("currenciestab.date") << T("currenciestab.rate"));
    p.table->setModel(p.model);
    p.table->setMinimumHeight(120);
    layout->addWidget(p.table, 1);
    QGridLayout *form = new QGridLayout;
    p.date = ui::dateEdit(localToday(m_services.clock()));
    p.date->setObjectName(named("rateDate", place));
    p.rate = new QLineEdit;
    p.rate->setObjectName(named("rate", place));
    p.rate->setPlaceholderText(T("currenciestab.for_example_32_45"));
    p.saveRate = new QPushButton(T("currenciestab.save_this_rate"));
    p.saveRate->setObjectName(named("saveRate", place));
    p.deleteRate = new QPushButton(T("currenciestab.delete_this_rate"));
    p.deleteRate->setObjectName(named("deleteRate", place));
    form->addWidget(ui::plainLabel(T("currenciestab.date")), 0, 0);
    form->addWidget(p.date, 0, 1);
    form->addWidget(ui::plainLabel(T("currenciestab.rate")), 1, 0);
    form->addWidget(p.rate, 1, 1);
    QHBoxLayout *buttons = new QHBoxLayout;
    buttons->addWidget(p.saveRate);
    buttons->addWidget(p.deleteRate);
    buttons->addStretch(1);
    form->addLayout(buttons, 2, 1);
    form->setColumnStretch(1, 1);
    layout->addLayout(form);

    connect(p.saveRate, &QPushButton::clicked, this, [this, place]() { saveRate(place); });
    connect(p.rate, &QLineEdit::returnPressed, this, [this, place]() { saveRate(place); });
    connect(p.deleteRate, &QPushButton::clicked, this, [this, place]() { deleteRate(place); });
    return box;
}

void CurrenciesTab::refresh()
{
    try {
        for (int i = 0; i < 3; ++i) {
            const Currency c = m_services.currencies().atPlace(i);
            m_name[i]->setText(c.name);
            m_symbol[i]->setText(c.symbol);
            m_name[i]->setEnabled(c.isValid());
            m_symbol[i]->setEnabled(c.isValid());
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    showRates(1);
    showRates(2);
}

void CurrenciesTab::showRates(int place)
{
    RatesPanel &p = m_rates[place];
    p.model->removeRows(0, p.model->rowCount());
    bool shown = false;
    try {
        const Currency home = m_services.currencies().home();
        const Currency c = m_services.currencies().atPlace(place);
        shown = c.isValid();
        p.box->setTitle(T("currenciestab.rates_of").arg(c.name));
        p.hint->setText(shown ? T("currenciestab.how_many_one_is_worth").arg(home.name, c.name) : QString());
        if (shown) {
            for (const ExchangeRate &rate : m_services.currencies().rates(c.code)) {
                p.model->appendRow(QList<QStandardItem *>()
                                   << ui::cell(toDateText(rate.date), false, rate.id)
                                   << ui::cell(m_services.currencies().describeRate(c.code, rate.rate)));
            }
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    p.table->resizeColumnsToContents();
    p.date->setEnabled(shown);
    p.rate->setEnabled(shown);
    p.saveRate->setEnabled(shown);
    p.deleteRate->setEnabled(shown && p.model->rowCount() > 0);
}

void CurrenciesTab::save()
{
    try {
        for (int i = 0; i < 3; ++i) {
            Currency c = m_services.currencies().atPlace(i);
            if (!c.isValid())
                continue;
            const QString code = c.code;
            c.name = m_name[i]->text();
            c.symbol = m_symbol[i]->text();
            m_services.currencies().update(code, c);
        }
        ui::setMessage(m_message, T("currenciestab.currencies_saved"), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    refresh();
}

void CurrenciesTab::saveRate(int place)
{
    RatesPanel &p = m_rates[place];
    qint64 rate = 0;
    if (!parseRate(p.rate->text(), &rate)) {
        ui::setMessage(m_message, T("currenciestab.enter_rate_as_number_above"));
        p.rate->setFocus();
        return;
    }
    try {
        m_services.currencies().saveRate(m_services.currencies().atPlace(place).code, p.date->date(), rate);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    p.rate->clear();
    ui::setMessage(m_message, T("currenciestab.rate_saved"), false);
    showRates(place);
}

void CurrenciesTab::deleteRate(int place)
{
    RatesPanel &p = m_rates[place];
    const qint64 id = ui::selectedId(p.table);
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
    showRates(place);
}

} // namespace rm
