#ifndef RM_SALESPAGE_H
#define RM_SALESPAGE_H

#include <QDate>
#include <QWidget>

class QCalendarWidget;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QTableWidgetItem;

namespace rm {

class Services;

// The "Daily sales" page (FR-S1 to FR-S4): a calendar that shows which days have sales, and the sheet for the
// chosen day.
class SalesPage : public QWidget
{
    Q_OBJECT

public:
    explicit SalesPage(Services &services, QWidget *parent = nullptr);

    QDate date() const { return m_date; }
    bool hasChanges() const { return m_dirty; }
    QCalendarWidget *calendar() const { return m_calendar; }

    // For tests: types into a dish's row, as the manager would.
    bool setQuantity(qint64 dishId, const QString &text);
    bool setPrice(qint64 dishId, const QString &text);
    void setOtherRevenue(const QString &amount, const QString &note);
    QString totalsText() const;
    QString messageText() const;

public slots:
    void refresh();
    // Moves to another day. With unsaved changes it asks first; returns false if the manager says no.
    bool goToDate(const QDate &date);
    bool save();
    void revert();

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void calendarChanged();
    void markCalendar();
    void itemChanged(QTableWidgetItem *item);
    void otherChanged();

private:
    void load(const QDate &date);
    void updateTotals();
    void setDirty(bool dirty);
    int rowOf(qint64 dishId) const;

    Services &m_services;
    QDate m_date;
    bool m_dirty;
    bool m_loading;
    bool m_closed;
    bool m_entryWarning; // the message is about an entry that isn't valid
    QCalendarWidget *m_calendar;
    QLabel *m_header;
    QLabel *m_status;
    QTableWidget *m_table;
    QLineEdit *m_otherAmount;
    QLineEdit *m_otherNote;
    QLabel *m_totals;
    QLabel *m_message;
    QPushButton *m_save;
    QPushButton *m_revert;
};

} // namespace rm

#endif
