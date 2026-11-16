#ifndef RM_RATEINPUT_H
#define RM_RATEINPUT_H

#include <QDate>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;

namespace rm {

class Services;

// The exchange rate of an amount in another currency (FR-C4, FR-C6): filled in from the rate list for the date,
// and editable, with the choice to save what was typed to the list. Hidden for the home currency.
class RateInput : public QWidget
{
    Q_OBJECT

public:
    explicit RateInput(Services &services, QWidget *parent = nullptr);

    // Shows the rate for this currency on this date.
    void update(const QString &code, const QDate &date);
    bool isForeign() const { return m_foreign; }
    // kRateOne for the home currency. Returns false and sets *error if the typed rate isn't one.
    bool read(qint64 *rate, QString *error) const;
    bool saveRequested() const;

signals:
    void changed();

private:
    Services &m_services;
    bool m_foreign;
    QString m_code;
    QLineEdit *m_rate;
    QLabel *m_info;
    QCheckBox *m_save;
};

} // namespace rm

#endif
