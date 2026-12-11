#ifndef RM_CURRENCIESTAB_H
#define RM_CURRENCIESTAB_H

#include <QWidget>

class QDateEdit;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStandardItemModel;
class QTableView;

namespace rm {

class Services;

// Settings > Currencies (2026-12-10): the three fixed currencies, 内货, 外货1 and 外货2, with only their names and
// symbols, and the exchange rates of the two foreign ones.
class CurrenciesTab : public QWidget
{
    Q_OBJECT

public:
    explicit CurrenciesTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();
    // Saves the names and symbols.
    void save();

private:
    // The rates of the second (1) or third (2) currency.
    struct RatesPanel
    {
        QGroupBox *box = nullptr;
        QLabel *hint = nullptr;
        QTableView *table = nullptr;
        QStandardItemModel *model = nullptr;
        QDateEdit *date = nullptr;
        QLineEdit *rate = nullptr;
        QPushButton *saveRate = nullptr;
        QPushButton *deleteRate = nullptr;
    };

    QWidget *buildRates(int place);
    void showRates(int place);
    void saveRate(int place);
    void deleteRate(int place);

    Services &m_services;
    QLineEdit *m_name[3];
    QLineEdit *m_symbol[3];
    RatesPanel m_rates[3]; // [1] and [2]
    QLabel *m_message;
};

} // namespace rm

#endif
