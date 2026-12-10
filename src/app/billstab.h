#ifndef RM_BILLSTAB_H
#define RM_BILLSTAB_H

#include "bills.h"

#include <QDate>
#include <QWidget>

class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QStandardItemModel;
class QTableView;
class QTableWidget;
class QTableWidgetItem;

namespace rm {

class Services;

// Daily sales > Bills (FR-B1 to FR-B6, UI-DESIGN 4.1): the day's bills on the left, the bill being entered on
// the right.
class BillsTab : public QWidget
{
    Q_OBJECT

public:
    explicit BillsTab(Services &services, QWidget *parent = nullptr);

    QDate date() const { return m_date; }
    // The bill in the editor; 0 while a new one is entered.
    qint64 billId() const { return m_billId; }
    bool hasChanges() const { return m_dirty; }
    QList<BillLine> lines() const { return m_lines; }
    QString totalText() const;
    QString owedText() const;
    QString messageText() const;

    // The value of the dish list's "Extra charge" item.
    static const qint64 kExtraCharge = -1;

public slots:
    void refresh();
    // With unsaved changes it asks first; returns false if the user says no.
    bool goToDate(const QDate &date);
    bool openBill(qint64 id);
    void newBill();
    bool save();
    bool saveNext();
    void cancelBill();
    void addLine();
    void removeLine();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void billChosen();
    void roomChanged();
    void lineEdited(QTableWidgetItem *item);
    void updateTotals();
    void addCustomer();
    void edited();

private:
    // The lines' total in the home (0), second (1) or third (2) currency.
    static qint64 totalOf(const QList<BillLine> &lines, int place);
    // Puts what is still owed, in that currency, in its "paid now" box and clears the others.
    void payAllIn(int place);
    void fillList();
    void fillRooms(qint64 roomId, qint64 tableId);
    void fillTables(qint64 tableId);
    void fillCustomers(qint64 select);
    void fillDishes();
    void load(const Bill &bill);
    void showLines();
    void setEditable(bool editable);
    // What the "paid now" boxes hold, in the three currencies; false if one can't be read.
    bool readPaid(qint64 paid[3]) const;
    void setDirty(bool dirty);
    void changeQuantity(int delta);
    // "owing" shows in red, "settled" in green (style.qss).
    void setOwed(const QString &text, const char *state);
    bool askToLeave();

    Services &m_services;
    QDate m_date;
    qint64 m_billId;
    int m_number;
    QList<BillLine> m_lines;
    bool m_dirty;
    bool m_loading;
    bool m_editable;
    int m_invalidCells;

    QDateEdit *m_dateEdit;
    QPushButton *m_previous;
    QPushButton *m_next;
    QPushButton *m_today;
    QLabel *m_dayStatus;
    QTableView *m_list;
    QStandardItemModel *m_model;
    QLabel *m_dayTotal;
    QPushButton *m_newBill;

    QLabel *m_title;
    QComboBox *m_room;
    QComboBox *m_table;
    QComboBox *m_customer;
    QPushButton *m_addCustomer;
    QTableWidget *m_linesTable;
    QComboBox *m_dish;
    QSpinBox *m_quantity;
    QPushButton *m_addLine;
    QPushButton *m_removeLine;
    QLabel *m_total;
    QLineEdit *m_paid[3];
    QLabel *m_code[3];
    QPushButton *m_all[3];
    QLabel *m_owed;
    QLineEdit *m_note;
    QPushButton *m_save;
    QPushButton *m_saveNext;
    QLineEdit *m_cancelReason;
    QPushButton *m_cancel;
    QLabel *m_message;
};

} // namespace rm

#endif
