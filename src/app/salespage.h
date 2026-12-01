#ifndef RM_SALESPAGE_H
#define RM_SALESPAGE_H

#include <QDate>
#include <QWidget>

class QCalendarWidget;
class QLabel;
class QStandardItemModel;
class QTabWidget;
class QTableView;
class QTableWidget;

namespace rm {

class BillsTab;
class Services;

// Daily sales > Day summary (FR-B5, admins): a calendar that shows which days have sales (FR-S4), and the chosen
// day's totals per dish and per room, added up from its bills. Read-only. Days entered on the version 1 sheet
// are shown as they were entered.
class DaySummaryTab : public QWidget
{
    Q_OBJECT

public:
    explicit DaySummaryTab(Services &services, QWidget *parent = nullptr);

    QDate date() const { return m_date; }
    QCalendarWidget *calendar() const { return m_calendar; }
    QString totalsText() const;

public slots:
    void refresh();
    void goToDate(const QDate &date);

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void markCalendar();

private:
    void load(const QDate &date);

    Services &m_services;
    QDate m_date;
    QCalendarWidget *m_calendar;
    QLabel *m_header;
    QLabel *m_status;
    QTableWidget *m_table;
    QTableView *m_rooms;
    QStandardItemModel *m_roomsModel;
    QLabel *m_totals;
    QLabel *m_message;
};

// The "Daily sales" page: Bills for everyone, and the Day summary for admins.
class SalesPage : public QWidget
{
    Q_OBJECT

public:
    explicit SalesPage(Services &services, QWidget *parent = nullptr);

    QTabWidget *tabs() const { return m_tabs; }
    BillsTab *bills() const { return m_bills; }
    // Null for a clerk.
    DaySummaryTab *summary() const { return m_summary; }

public slots:
    void refresh();

private:
    QTabWidget *m_tabs;
    BillsTab *m_bills;
    DaySummaryTab *m_summary;
};

} // namespace rm

#endif
