#ifndef RM_FIRSTRUNDIALOG_H
#define RM_FIRSTRUNDIALOG_H

#include "money.h"

#include <QDialog>
#include <QList>

class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace rm {

class Services;

// First run (FR-A1, FR-C1): the restaurant's name, the home currency, and the manager's username and password.
class FirstRunDialog : public QDialog
{
    Q_OBJECT

public:
    explicit FirstRunDialog(Services &services, QWidget *parent = nullptr);

private slots:
    void currencyChosen(int index);
    void create();

private:
    Services &m_services;
    QList<Currency> m_currencies;
    QLineEdit *m_restaurant;
    QComboBox *m_currency;
    QLineEdit *m_code;
    QLineEdit *m_currencyName;
    QLineEdit *m_symbol;
    QSpinBox *m_decimals;
    QLineEdit *m_username;
    QLineEdit *m_password;
    QLineEdit *m_again;
    QLabel *m_message;
};

} // namespace rm

#endif
