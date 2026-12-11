#ifndef RM_REPORTSPAGE_H
#define RM_REPORTSPAGE_H

#include "reports.h"

#include <QWidget>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDateEdit;
class QLabel;
class QListWidget;
class QPushButton;
class QTableView;
class QVBoxLayout;

namespace rm {

class ChartView;
class Services;

// The "Reports" page (section 9): the list of reports on the left; the period, options, chart and tables of the
// chosen one on the right. Every report exports to CSV and prints or saves as PDF.
class ReportsPage : public QWidget
{
    Q_OBJECT

public:
    explicit ReportsPage(Services &services, QWidget *parent = nullptr);

    bool selectReport(ReportId id);
    ReportId currentReport() const;
    const Report &report() const { return m_report; }
    void setPeriod(PeriodPreset preset);
    void setCustomPeriod(const QDate &from, const QDate &to);
    void setGrouping(Grouping grouping);
    void setIngredient(qint64 id);
    void setSupplier(qint64 id);
    void setCustomer(qint64 id);
    // The currency every amount is shown in: 0 home, 1 second, 2 third (2026-12-10).
    void setCurrency(int place);
    int currency() const;

    bool exportCsv(const QString &path, QString *error) const;
    bool exportPdf(const QString &path, QString *error) const;

public slots:
    void refresh();
    void runReport();

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void reportChosen();
    void presetChosen();
    void print();
    void savePdf();
    void saveCsv();

private:
    void fillPickers();
    void fitList();
    void showReport();
    QString restaurantName() const;

    Services &m_services;
    bool m_loading;
    Report m_report;
    QListWidget *m_list;
    QLabel *m_title;
    QWidget *m_periodRow;
    QComboBox *m_preset;
    QDateEdit *m_from;
    QDateEdit *m_to;
    QComboBox *m_grouping;
    QLabel *m_groupingLabel;
    QComboBox *m_ingredient;
    QLabel *m_ingredientLabel;
    QComboBox *m_supplier;
    QLabel *m_supplierLabel;
    QComboBox *m_customer;
    QLabel *m_customerLabel;
    QCheckBox *m_byLocation;
    QButtonGroup *m_currency;
    QPushButton *m_currencyButtons[3];
    QLabel *m_summary;
    ChartView *m_chart;
    QWidget *m_sections;
    QVBoxLayout *m_sectionsLayout;
    QLabel *m_notes;
    QLabel *m_message;
};

} // namespace rm

#endif
