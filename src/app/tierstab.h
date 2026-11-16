#ifndef RM_TIERSTAB_H
#define RM_TIERSTAB_H

#include <QWidget>

class QLabel;
class QTableWidget;

namespace rm {

class Services;

// Settings > Supplier tiers (RS-2): the tiers by share of spend over the last 12 months.
class SupplierTiersTab : public QWidget
{
    Q_OBJECT

public:
    explicit SupplierTiersTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();
    void save();

private slots:
    void addTier();
    void removeTier();

private:
    Services &m_services;
    QTableWidget *m_table;
    QLabel *m_current;
    QLabel *m_message;
};

} // namespace rm

#endif
