#ifndef RM_STOCKENTRYTAB_H
#define RM_STOCKENTRYTAB_H

#include <QWidget>

class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QStandardItemModel;
class QTableView;

namespace rm {

class Services;

// Stock > Stock in & out: opening stock (FR-I3), and waste, staff meals and kitchen use (FR-I4), with the recent
// entries and a way to reverse one.
class StockEntryTab : public QWidget
{
    Q_OBJECT

public:
    explicit StockEntryTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void kindChanged();
    void ingredientChanged();
    void record();
    void reverse();
    void updateButtons();

private:
    void fillIngredients();
    void fillRecent();

    Services &m_services;
    QComboBox *m_kind;
    QDateEdit *m_date;
    QComboBox *m_ingredient;
    QLineEdit *m_quantity;
    QLabel *m_quantityUnit;
    QLabel *m_costLabel;
    QLineEdit *m_unitCost;
    QLabel *m_reasonLabel;
    QComboBox *m_reason;
    QLineEdit *m_note;
    QLabel *m_stockInfo;
    QPushButton *m_record;
    QLabel *m_message;
    QTableView *m_recent;
    QStandardItemModel *m_model;
    QPushButton *m_reverse;
};

} // namespace rm

#endif
