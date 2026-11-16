#ifndef RM_COUNTSTAB_H
#define RM_COUNTSTAB_H

#include <QDialog>
#include <QWidget>

class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QStandardItem;
class QStandardItemModel;
class QTableView;

namespace rm {

class Services;

// Starts a stock count: the date and what to count (FR-I5).
class NewCountDialog : public QDialog
{
    Q_OBJECT

public:
    explicit NewCountDialog(Services &services, QWidget *parent = nullptr);

    qint64 countId() const { return m_countId; }

private slots:
    void scopeChanged();
    void dateChanged();
    void create();

private:
    Services &m_services;
    qint64 m_countId;
    QDateEdit *m_date;
    QComboBox *m_scope;
    QComboBox *m_scopeItem;
    QLineEdit *m_note;
    QLabel *m_salesWarning;
    QLabel *m_message;
};

// The count sheet: expected, counted and the difference for each ingredient. Counted quantities are typed into the
// table; posting writes the differences and closes stock up to the count's date.
class CountDialog : public QDialog
{
    Q_OBJECT

public:
    CountDialog(Services &services, qint64 countId, QWidget *parent = nullptr);

    // For tests: types a counted quantity into an ingredient's row, as the manager would.
    bool enterCounted(qint64 ingredientId, const QString &text);

private slots:
    void itemChanged(QStandardItem *item);
    void post();

private:
    void load();
    void updateFigures();

    Services &m_services;
    qint64 m_countId;
    bool m_loading;
    QLabel *m_header;
    QLabel *m_salesWarning;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLabel *m_summary;
    QLabel *m_message;
    QPushButton *m_post;
};

// Stock > Counts: the list of counts.
class CountsTab : public QWidget
{
    Q_OBJECT

public:
    explicit CountsTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void newCount();
    void openCount();
    void deleteDraft();
    void updateButtons();

private:
    Services &m_services;
    QLabel *m_closed;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QPushButton *m_open;
    QPushButton *m_delete;
    QLabel *m_message;
};

} // namespace rm

#endif
