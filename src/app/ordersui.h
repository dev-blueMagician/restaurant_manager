#ifndef RM_ORDERSUI_H
#define RM_ORDERSUI_H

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

namespace rm {

class Services;

// Writes or changes a draft purchase order (FR-P3).
class OrderDialog : public QDialog
{
    Q_OBJECT

public:
    // orderId 0 writes a new order.
    OrderDialog(Services &services, qint64 orderId, QWidget *parent = nullptr);
    qint64 orderId() const { return m_orderId; }

    // For tests and the add-line row.
    void addLine(qint64 itemId, const QString &packs, const QString &price);
    int lineCount() const;

private slots:
    void supplierChanged();
    void itemPicked();
    void addLineClicked();
    void removeLine();
    void updateTotal();
    void save();

private:
    void fillItems();

    Services &m_services;
    qint64 m_orderId;
    bool m_loading;
    QComboBox *m_supplier;
    QDateEdit *m_orderDate;
    QCheckBox *m_hasExpected;
    QDateEdit *m_expectedDate;
    QComboBox *m_currency;
    QTableWidget *m_lines;
    QComboBox *m_newItem;
    QLineEdit *m_newPacks;
    QLineEdit *m_newPrice;
    QLineEdit *m_note;
    QLabel *m_total;
    QLabel *m_message;
};

// Purchasing > Purchase orders.
class OrdersTab : public QWidget
{
    Q_OBJECT

public:
    explicit OrdersTab(Services &services, QWidget *parent = nullptr);

    // Saves an order as a PDF to send to the supplier. Returns false and sets *error if it can't.
    bool exportPdf(qint64 orderId, const QString &path, QString *error) const;

public slots:
    void refresh();

private slots:
    void newOrder();
    void editOrder();
    void markSent();
    void receive();
    void cancelOrder();
    void deleteDraft();
    void savePdf();
    void print();
    void updateButtons();

private:
    Services &m_services;
    QComboBox *m_supplier;
    QCheckBox *m_showClosed;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QPushButton *m_edit;
    QPushButton *m_send;
    QPushButton *m_receive;
    QPushButton *m_cancel;
    QPushButton *m_delete;
    QPushButton *m_pdf;
    QPushButton *m_print;
    QLabel *m_message;
};

} // namespace rm

#endif
