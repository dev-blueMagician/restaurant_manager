#ifndef RM_MOVEMENTSTAB_H
#define RM_MOVEMENTSTAB_H

#include "stock.h"

#include <QWidget>

class QComboBox;
class QDateEdit;
class QLabel;
class QStandardItemModel;
class QTableView;

namespace rm {

class Services;

// Stock > Movements: the stock ledger, filtered by ingredient, date and type, and exported to CSV (FR-I8).
class MovementsTab : public QWidget
{
    Q_OBJECT

public:
    explicit MovementsTab(Services &services, QWidget *parent = nullptr);

    MovementFilter filter() const;
    // Writes the filtered movements to a CSV file. Returns false and sets *error if it can't.
    bool exportTo(const QString &path, QString *error) const;

public slots:
    void refresh();

private slots:
    void exportCsv();

private:
    void fillIngredients();

    Services &m_services;
    QComboBox *m_ingredient;
    QComboBox *m_kind;
    QDateEdit *m_from;
    QDateEdit *m_to;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLabel *m_summary;
    QLabel *m_message;
};

} // namespace rm

#endif
