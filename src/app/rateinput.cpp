#include "rateinput.h"
#include "texts.h"

#include "clock.h"
#include "currencies.h"
#include "error.h"
#include "money.h"
#include "services.h"
#include "uihelpers.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace rm {

RateInput::RateInput(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
    , m_foreign(false)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    QHBoxLayout *row = new QHBoxLayout;
    m_rate = new QLineEdit;
    m_rate->setObjectName(QStringLiteral("rate"));
    QLabel *label = new QLabel(T("rateinput.exchange_rate"));
    label->setBuddy(m_rate);
    row->addWidget(label);
    row->addWidget(m_rate, 1);
    layout->addLayout(row);
    m_info = ui::plainLabel();
    m_info->setObjectName(QStringLiteral("rateInfo"));
    m_info->setWordWrap(true);
    layout->addWidget(m_info);
    m_save = new QCheckBox(T("rateinput.save_this_rate_to_rate"));
    m_save->setObjectName(QStringLiteral("saveRate"));
    layout->addWidget(m_save);
    connect(m_rate, &QLineEdit::textChanged, this, &RateInput::changed);
    setVisible(false);
}

void RateInput::update(const QString &code, const QDate &date)
{
    try {
        const Currency home = m_services.currencies().home();
        m_code = code;
        m_foreign = !code.isEmpty() && code != home.code;
        setVisible(m_foreign);
        const QSignalBlocker blocker(m_rate);
        if (!m_foreign) {
            m_rate->setText(QStringLiteral("1"));
            m_info->clear();
            m_save->setChecked(false);
        } else {
            ExchangeRate found;
            if (m_services.currencies().rateOn(code, date, &found)) {
                m_rate->setText(formatRate(found.rate));
                m_info->setText(T("rateinput.1_from_rate_list_for")
                                    .arg(m_services.currencies().find(code).name, formatRate(found.rate), home.name,
                                         toDateText(found.date)));
                m_save->setChecked(false);
            } else {
                m_rate->clear();
                m_info->setText(T("rateinput.there_is_no_rate_on")
                                    .arg(m_services.currencies().find(code).name, toDateText(date), home.name));
                m_save->setChecked(true);
            }
        }
    } catch (const Error &e) {
        m_info->setText(e.message());
    }
    emit changed();
}

bool RateInput::read(qint64 *rate, QString *error) const
{
    if (!m_foreign) {
        *rate = kRateOne;
        return true;
    }
    if (!parseRate(m_rate->text(), rate)) {
        QString home;
        try {
            home = m_services.currencies().home().name;
            *error = T("rateinput.enter_exchange_rate_how_many").arg(home, m_services.currencies().find(m_code).name);
        } catch (const Error &) {
            *error = T("rateinput.enter_exchange_rate_how_many").arg(home, m_code);
        }
        return false;
    }
    return true;
}

bool RateInput::saveRequested() const
{
    return m_foreign && m_save->isChecked();
}

} // namespace rm
