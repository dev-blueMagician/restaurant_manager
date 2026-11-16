#ifndef RM_RECEIPTSUI_H
#define RM_RECEIPTSUI_H

#include <QDialog>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QStandardItemModel;
class QTableView;
class QTableWidget;
class QTableWidgetItem;

namespace rm {

class Services;
struct ReceiptInput;

// Enters a delivery (FR-P4): against a purchase order, whose outstanding lines are filled in, or as a direct
// purchase. The figures, the home-currency equivalent and price alerts update as you type.
class ReceiptDialog : public QDialog
{
    Q_OBJECT

public:
    // With an orderId, the dialog starts from that order.
    ReceiptDialog(Services &services, qint64 orderId = 0, QWidget *parent = nullptr);

    qint64 receiptId() const { return m_receiptId; }

    // For tests and the add-line row: adds a line for a catalogue item.
    void addLine(qint64 itemId, const QString &packs, const QString &price, qint64 orderLineId = 0);
    int lineCount() const;

private slots:
    void supplierChanged();
    void orderChanged();
    void rateSourceChanged();
    void addLineClicked();
    void removeLine();
    void itemPicked();
    void recalculate();
    void post();

private:
    void fillOrders(qint64 select);
    void fillItems();
    bool buildInput(ReceiptInput *input, QString *error) const;

    Services &m_services;
    qint64 m_receiptId;
    bool m_loading;
    QComboBox *m_supplier;
    QComboBox *m_order;
    QDateEdit *m_date;
    QLineEdit *m_invoiceNumber;
    QDateEdit *m_invoiceDate;
    QComboBox *m_currency;
    QLineEdit *m_rate;
    QLabel *m_rateInfo;
    QCheckBox *m_saveRate;
    QTableWidget *m_lines;
    QComboBox *m_newItem;
    QLineEdit *m_newPacks;
    QLineEdit *m_newPrice;
    QLineEdit *m_discount;
    QLineEdit *m_charges;
    QLineEdit *m_note;
    QLabel *m_totals;
    QLabel *m_message;
    QPushButton *m_post;
};

// Shows a posted delivery, with the way to reverse it (FR-P7) or return goods from it (FR-P6).
class ReceiptViewDialog : public QDialog
{
    Q_OBJECT

public:
    ReceiptViewDialog(Services &services, qint64 receiptId, QWidget *parent = nullptr);

private slots:
    void reverse();
    void returnGoods();

private:
    void load();

    Services &m_services;
    qint64 m_receiptId;
    QLabel *m_header;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLabel *m_totals;
    QLineEdit *m_reason;
    QPushButton *m_reverse;
    QPushButton *m_returnGoods;
    QLabel *m_why;
    QLabel *m_message;
};

// Purchasing > Deliveries.
class ReceiptsTab : public QWidget
{
    Q_OBJECT

public:
    explicit ReceiptsTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void newReceipt();
    void openReceipt();

private:
    Services &m_services;
    QComboBox *m_supplier;
    QDateEdit *m_from;
    QDateEdit *m_to;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLabel *m_summary;
    QLabel *m_message;
};

} // namespace rm

#endif
