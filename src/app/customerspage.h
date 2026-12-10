#ifndef RM_CUSTOMERSPAGE_H
#define RM_CUSTOMERSPAGE_H

#include "reports.h"

#include <QDialog>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QStandardItemModel;
class QTableView;
class QTableWidget;
class QVBoxLayout;

namespace rm {

class Services;

// Adds or changes a customer (FR-K1).
class CustomerDialog : public QDialog
{
    Q_OBJECT

public:
    // id 0 adds a new customer.
    CustomerDialog(Services &services, qint64 id, QWidget *parent = nullptr);
    qint64 customerId() const { return m_id; }

public slots:
    void save();

private:
    Services &m_services;
    qint64 m_id;
    QLineEdit *m_name;
    QLineEdit *m_phone;
    QPlainTextEdit *m_contact;
    QPlainTextEdit *m_note;
    QLabel *m_message;
};

// Takes a payment from a customer (FR-K3): an amount in each currency, and the bills it pays, oldest first unless
// some are ticked.
class CustomerPaymentDialog : public QDialog
{
    Q_OBJECT

public:
    CustomerPaymentDialog(Services &services, qint64 customerId, QWidget *parent = nullptr);
    qint64 paymentId() const { return m_paymentId; }
    QString previewText() const;

public slots:
    void save();
    void updatePreview();

private:
    // The amounts paid in the three currencies; false if one can't be read.
    bool readAmounts(CustomerPaymentInput *in) const;
    QList<qint64> chosenBills() const;

    Services &m_services;
    qint64 m_customerId;
    qint64 m_paymentId;
    QDateEdit *m_date;
    QLineEdit *m_amount[3];
    QComboBox *m_method;
    QLineEdit *m_note;
    QTableWidget *m_bills;
    QLabel *m_preview;
    QLabel *m_message;
};

// A customer's statement (FR-K4) for a period, to print, save as PDF or export to CSV.
class StatementDialog : public QDialog
{
    Q_OBJECT

public:
    StatementDialog(Services &services, qint64 customerId, QWidget *parent = nullptr);
    const Report &report() const { return m_report; }
    void setPeriod(const QDate &from, const QDate &to);

public slots:
    void refresh();

private slots:
    void print();
    void savePdf();
    void saveCsv();

private:
    QString restaurantName() const;

    Services &m_services;
    qint64 m_customerId;
    Report m_report;
    QDateEdit *m_from;
    QDateEdit *m_to;
    QLabel *m_summary;
    QVBoxLayout *m_sections;
    QLabel *m_notes;
    QLabel *m_message;
};

// The "Customers" page (section 15.5): who owes what, their unpaid bills and payments.
class CustomersPage : public QWidget
{
    Q_OBJECT

public:
    explicit CustomersPage(Services &services, QWidget *parent = nullptr);
    qint64 selectedCustomer() const;
    bool selectCustomer(qint64 id);

public slots:
    void refresh();

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void newCustomer();
    void editCustomer();
    void takePayment();
    void showStatement();
    void toggleCustomer();
    void voidPayment();
    void customerChosen();
    void filterChanged();

private:
    Services &m_services;
    QLineEdit *m_filter;
    QCheckBox *m_showInactive;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QPushButton *m_toggle;
    QLabel *m_detailTitle;
    QTableView *m_unpaid;
    QStandardItemModel *m_unpaidModel;
    QTableView *m_payments;
    QStandardItemModel *m_paymentsModel;
    QLineEdit *m_voidReason;
    QPushButton *m_void;
    QLabel *m_message;
};

} // namespace rm

#endif
