#ifndef RM_HOMEPAGE_H
#define RM_HOMEPAGE_H

#include <QWidget>

class QLabel;
class QStandardItemModel;
class QTableView;

namespace rm {

class Services;

// The home screen: the dashboard of section 9.
class HomePage : public QWidget
{
    Q_OBJECT

public:
    explicit HomePage(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

signals:
    // One of MainWindow's pages.
    void pageRequested(int page);

protected:
    void showEvent(QShowEvent *event) override;

private:
    Services &m_services;
    QLabel *m_today;
    QLabel *m_week;
    QLabel *m_month;
    QLabel *m_foodCost;
    QLabel *m_todayDetail;
    QLabel *m_weekDetail;
    QLabel *m_monthDetail;
    QLabel *m_foodCostDetail;
    QLabel *m_lowStockTitle;
    QTableView *m_lowStock;
    QStandardItemModel *m_lowStockModel;
    QLabel *m_payablesTitle;
    QTableView *m_payables;
    QStandardItemModel *m_payablesModel;
    QLabel *m_pricesTitle;
    QTableView *m_prices;
    QStandardItemModel *m_pricesModel;
    QLabel *m_customersTitle;
    QTableView *m_customers;
    QStandardItemModel *m_customersModel;
    QLabel *m_missingSales;
    QLabel *m_drafts;
    QLabel *m_message;
};

} // namespace rm

#endif
