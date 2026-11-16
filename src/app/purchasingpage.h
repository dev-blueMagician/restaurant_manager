#ifndef RM_PURCHASINGPAGE_H
#define RM_PURCHASINGPAGE_H

#include <QWidget>

class QCheckBox;
class QDateEdit;
class QLabel;
class QStandardItemModel;
class QTabWidget;
class QTableView;

namespace rm {

class Services;

// Purchasing > Price changes: prices on deliveries that moved by more than the alert level (FR-P5).
class PriceChangesTab : public QWidget
{
    Q_OBJECT

public:
    explicit PriceChangesTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private:
    Services &m_services;
    QDateEdit *m_from;
    QDateEdit *m_to;
    QCheckBox *m_all;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLabel *m_summary;
};

// The "Purchasing" page (section 6): deliveries, purchase orders, returns and price changes.
class PurchasingPage : public QWidget
{
    Q_OBJECT

public:
    enum Tab { DeliveriesTabIndex, OrdersTabIndex, ReturnsTabIndex, PriceChangesTabIndex };

    explicit PurchasingPage(Services &services, QWidget *parent = nullptr);
    QTabWidget *tabs() const { return m_tabs; }

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void refreshCurrent();

private:
    QTabWidget *m_tabs;
};

} // namespace rm

#endif
