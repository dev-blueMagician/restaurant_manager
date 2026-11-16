#include "rateinput.h"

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
    QLabel *label = new QLabel(tr("Exchange &rate:"));
    label->setBuddy(m_rate);
    row->addWidget(label);
    row->addWidget(m_rate, 1);
    layout->addLayout(row);
    m_info = ui::plainLabel();
    m_info->setObjectName(QStringLiteral("rateInfo"));
    m_info->setWordWrap(true);
    layout->addWidget(m_info);
    m_save = new QCheckBox(tr("Save this rate to the rate list"));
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
                m_info->setText(tr("1 %1 = %2 %3, from the rate list for %4. Change it if your bank used another rate.")
                                    .arg(code, formatRate(found.rate), home.code, toDateText(found.date)));
                m_save->setChecked(false);
            } else {
                m_rate->clear();
                m_info->setText(tr("There is no %1 rate on or before %2. Enter how many %3 one %1 is worth.")
                                    .arg(code, toDateText(date), home.code));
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
            home = m_services.currencies().home().code;
        } catch (const Error &) {
        }
        *error = tr("Enter the exchange rate: how many %1 one %2 is worth.").arg(home, m_code);
        return false;
    }
    return true;
}

bool RateInput::saveRequested() const
{
    return m_foreign && m_save->isChecked();
}

} // namespace rm
