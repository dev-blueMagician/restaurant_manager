#ifndef RM_SUPPLIERSPAGE_H
#define RM_SUPPLIERSPAGE_H

#include <QDialog>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QStandardItemModel;
class QTabWidget;
class QTableView;

namespace rm {

class Services;

// Adds or edits a supplier (FR-P1).
class SupplierDialog : public QDialog
{
    Q_OBJECT

public:
    // id 0 adds a new supplier.
    SupplierDialog(Services &services, qint64 id, QWidget *parent = nullptr);
    qint64 supplierId() const { return m_id; }

private slots:
    void save();

private:
    Services &m_services;
    qint64 m_id;
    QLineEdit *m_name;
    QLineEdit *m_contact;
    QLineEdit *m_phone;
    QLineEdit *m_email;
    QPlainTextEdit *m_address;
    QLineEdit *m_taxNumber;
    QComboBox *m_currency;
    QSpinBox *m_terms;
    QComboBox *m_rating;
    QPlainTextEdit *m_notes;
    QCheckBox *m_active;
    QLabel *m_message;
};

// Adds or edits one item of a supplier's catalogue (FR-P2).
class SupplierItemDialog : public QDialog
{
    Q_OBJECT

public:
    // itemId 0 adds a new item to the supplier.
    SupplierItemDialog(Services &services, qint64 supplierId, qint64 itemId, QWidget *parent = nullptr);
    qint64 itemId() const { return m_itemId; }

private slots:
    void ingredientChanged();
    void save();

private:
    Services &m_services;
    qint64 m_supplierId;
    qint64 m_itemId;
    QComboBox *m_ingredient;
    QLineEdit *m_code;
    QLineEdit *m_name;
    QLineEdit *m_pack;
    QLineEdit *m_packSize;
    QLabel *m_packUnit;
    QCheckBox *m_hasPrice;
    QLineEdit *m_price;
    QComboBox *m_currency;
    QCheckBox *m_active;
    QLabel *m_message;
};

// Suppliers > Suppliers: the list, and the catalogue of the one chosen.
class SuppliersTab : public QWidget
{
    Q_OBJECT

public:
    explicit SuppliersTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void showCatalogue();
    void newSupplier();
    void editSupplier();
    void toggleSupplier();
    void deleteSupplier();
    void addItem();
    void editItem();
    void toggleItem();
    void deleteItem();

private:
    Services &m_services;
    QCheckBox *m_showInactive;
    QTableView *m_suppliers;
    QStandardItemModel *m_supplierModel;
    QLabel *m_catalogueTitle;
    QTableView *m_items;
    QStandardItemModel *m_itemModel;
    QPushButton *m_toggleSupplier;
    QPushButton *m_toggleItem;
    QLabel *m_message;
};

// Suppliers > Price comparison: what one ingredient costs per unit from each supplier (FR-P2).
class PriceComparisonTab : public QWidget
{
    Q_OBJECT

public:
    explicit PriceComparisonTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void showPrices();

private:
    Services &m_services;
    QComboBox *m_ingredient;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLabel *m_summary;
};

// The "Suppliers" page.
class SuppliersPage : public QWidget
{
    Q_OBJECT

public:
    explicit SuppliersPage(Services &services, QWidget *parent = nullptr);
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
