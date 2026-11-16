#ifndef RM_FINANCEPAGE_H
#define RM_FINANCEPAGE_H

#include <QDialog>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QStandardItemModel;
class QTabWidget;
class QTableView;
class QTableWidget;
class QTableWidgetItem;

namespace rm {

class RateInput;
class Services;

// Records a payment to a supplier and what it pays (FR-F2).
class PaymentDialog : public QDialog
{
    Q_OBJECT

public:
    // supplierId 0 lets the manager choose.
    PaymentDialog(Services &services, qint64 supplierId = 0, QWidget *parent = nullptr);
    qint64 paymentId() const { return m_paymentId; }

    // For tests: what the table says to pay against a delivery.
    bool setAllocation(qint64 receiptId, const QString &amount);
    QString summaryText() const;

public slots:
    void save();
    // Spreads the amount over the open deliveries, oldest due first.
    void spreadOldestFirst();

private slots:
    void supplierChanged();
    void currencyChanged();
    void amountChanged();
    void allocationEdited(QTableWidgetItem *item);
    void updateSummary();

private:
    void fillDeliveries();
    bool readAmount(qint64 *amount) const;

    Services &m_services;
    qint64 m_paymentId;
    bool m_loading;
    bool m_manual; // the manager has edited the allocations
    QComboBox *m_supplier;
    QDateEdit *m_date;
    QComboBox *m_currency;
    RateInput *m_rate;
    QLineEdit *m_amount;
    QComboBox *m_method;
    QLineEdit *m_reference;
    QLineEdit *m_note;
    QTableWidget *m_deliveries;
    QLabel *m_summary;
    QLabel *m_message;
};

// Records another expense (FR-F4).
class ExpenseDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ExpenseDialog(Services &services, QWidget *parent = nullptr);
    qint64 expenseId() const { return m_expenseId; }

public slots:
    void save();

private slots:
    void currencyChanged();

private:
    Services &m_services;
    qint64 m_expenseId;
    QDateEdit *m_date;
    QComboBox *m_category;
    QLineEdit *m_description;
    QComboBox *m_currency;
    RateInput *m_rate;
    QLineEdit *m_amount;
    QComboBox *m_method;
    QComboBox *m_supplier;
    QLineEdit *m_reference;
    QLineEdit *m_note;
    QLabel *m_message;
};

// Finance > Payables: what is owed, by delivery and by supplier (FR-F1).
class PayablesTab : public QWidget
{
    Q_OBJECT

public:
    explicit PayablesTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void pay();
    void useCredit();

private:
    Services &m_services;
    QComboBox *m_supplier;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QTableView *m_balances;
    QStandardItemModel *m_balanceModel;
    QLabel *m_summary;
    QLabel *m_message;
};

// Finance > Payments (FR-F2, FR-F3, FR-F6).
class PaymentsTab : public QWidget
{
    Q_OBJECT

public:
    explicit PaymentsTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void showDetails();
    void newPayment();
    void voidPayment();

private:
    Services &m_services;
    QComboBox *m_supplier;
    QDateEdit *m_from;
    QDateEdit *m_to;
    QCheckBox *m_showVoided;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLabel *m_details;
    QLineEdit *m_reason;
    QLabel *m_summary;
    QLabel *m_message;
};

// Finance > Expenses (FR-F4, FR-F6).
class ExpensesTab : public QWidget
{
    Q_OBJECT

public:
    explicit ExpensesTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void newExpense();
    void voidExpense();

private:
    Services &m_services;
    QDateEdit *m_from;
    QDateEdit *m_to;
    QComboBox *m_category;
    QCheckBox *m_showVoided;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLineEdit *m_reason;
    QLabel *m_summary;
    QLabel *m_message;
};

// Finance > Supplier statement (FR-F5).
class StatementTab : public QWidget
{
    Q_OBJECT

public:
    explicit StatementTab(Services &services, QWidget *parent = nullptr);

    bool exportPdf(const QString &path, QString *error) const;
    bool exportCsv(const QString &path, QString *error) const;

public slots:
    void refresh();
    void showStatement();

private slots:
    void print();
    void savePdf();
    void saveCsv();

private:
    QString fileStem() const;

    Services &m_services;
    QComboBox *m_supplier;
    QDateEdit *m_from;
    QDateEdit *m_to;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLabel *m_summary;
    QLabel *m_message;
};

// The "Finance" page.
class FinancePage : public QWidget
{
    Q_OBJECT

public:
    explicit FinancePage(Services &services, QWidget *parent = nullptr);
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
