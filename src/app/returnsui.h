#ifndef RM_RETURNSUI_H
#define RM_RETURNSUI_H

#include <QDialog>
#include <QWidget>

class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QStandardItemModel;
class QTableView;

namespace rm {

class Services;

// A return to supplier (FR-P6): the delivery line it came from, the quantity, the credit and the reason.
class ReturnDialog : public QDialog
{
    Q_OBJECT

public:
    // With a receiptId, the dialog starts from that delivery.
    ReturnDialog(Services &services, qint64 receiptId = 0, QWidget *parent = nullptr);
    qint64 returnId() const { return m_returnId; }

private slots:
    void supplierChanged();
    void receiptChanged();
    void lineChanged();
    void quantityChanged();
    void post();

private:
    Services &m_services;
    qint64 m_returnId;
    bool m_creditTouched;
    QComboBox *m_supplier;
    QComboBox *m_receipt;
    QComboBox *m_line;
    QDateEdit *m_date;
    QLineEdit *m_quantity;
    QLabel *m_unit;
    QLineEdit *m_credit;
    QLabel *m_creditCurrency;
    QLineEdit *m_reason;
    QLabel *m_info;
    QLabel *m_message;
};

// Purchasing > Returns.
class ReturnsTab : public QWidget
{
    Q_OBJECT

public:
    explicit ReturnsTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void newReturn();
    void reverseReturn();
    void updateButtons();

private:
    Services &m_services;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QPushButton *m_reverse;
    QLabel *m_message;
};

} // namespace rm

#endif
