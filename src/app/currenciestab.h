#ifndef RM_CURRENCIESTAB_H
#define RM_CURRENCIESTAB_H

#include <QDialog>
#include <QWidget>

class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QStandardItemModel;
class QTableView;

namespace rm {

class Services;

// Adds a currency, or edits one (FR-C1, FR-C2).
class CurrencyDialog : public QDialog
{
    Q_OBJECT

public:
    // An empty code adds a new currency.
    CurrencyDialog(Services &services, const QString &code, QWidget *parent = nullptr);

private slots:
    void save();

private:
    Services &m_services;
    QString m_code;
    QLineEdit *m_codeEdit;
    QLineEdit *m_name;
    QLineEdit *m_symbol;
    QSpinBox *m_decimals;
    QLabel *m_message;
};

// Settings > Currencies: the currencies and their exchange rates (section 4).
class CurrenciesTab : public QWidget
{
    Q_OBJECT

public:
    explicit CurrenciesTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void addCurrency();
    void editCurrency();
    void toggleActive();
    void showRates();
    void saveRate();
    void deleteRate();
    void saveSecond();

private:
    QString selectedCode() const;

    Services &m_services;
    QTableView *m_currencies;
    QStandardItemModel *m_currencyModel;
    QPushButton *m_toggle;
    QLabel *m_ratesTitle;
    QTableView *m_rates;
    QStandardItemModel *m_rateModel;
    QDateEdit *m_rateDate;
    QLineEdit *m_rate;
    QPushButton *m_saveRate;
    QComboBox *m_second;
    QLabel *m_secondInfo;
    QPushButton *m_deleteRate;
    QLabel *m_message;
};

} // namespace rm

#endif
