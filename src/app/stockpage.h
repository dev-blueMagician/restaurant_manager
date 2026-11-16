#ifndef RM_STOCKPAGE_H
#define RM_STOCKPAGE_H

#include <QWidget>

class QLabel;
class QStandardItemModel;
class QTabWidget;
class QTableView;

namespace rm {

class Services;

// Stock > Low stock: ingredients at or below their reorder level, with a suggested order (FR-I6).
class LowStockTab : public QWidget
{
    Q_OBJECT

public:
    explicit LowStockTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void createOrders();

private:
    Services &m_services;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLabel *m_summary;
    QLabel *m_message;
};

// The "Ingredients & stock" page (section 5): its tabs refresh whenever they are shown.
class StockPage : public QWidget
{
    Q_OBJECT

public:
    enum Tab { IngredientsTabIndex, EntryTabIndex, CountsTabIndex, MovementsTabIndex, LowStockTabIndex };

    explicit StockPage(Services &services, QWidget *parent = nullptr);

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
