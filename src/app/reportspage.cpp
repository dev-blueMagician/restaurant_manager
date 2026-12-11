#include "reportspage.h"
#include "texts.h"

#include "chartview.h"
#include "clock.h"
#include "currencies.h"
#include "currencyui.h"
#include "error.h"
#include "customers.h"
#include "pickers.h"
#include "reportview.h"
#include "services.h"
#include "settings.h"
#include "theme.h"
#include "uihelpers.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPdfWriter>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRegExp>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QTableView>
#include <QTextDocument>
#include <QUrl>
#include <QVBoxLayout>

namespace rm {

namespace {

const int RoleReport = Qt::UserRole;

} // namespace

ReportsPage::ReportsPage(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
    , m_loading(true)
{
    setObjectName(QStringLiteral("reportsPage"));
    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 12, 12, 12);
    outer->addWidget(ui::headingLabel(T("reportspage.reports")));
    QHBoxLayout *body = new QHBoxLayout;

    m_list = new QListWidget;
    m_list->setObjectName(QStringLiteral("reportList"));
    m_list->setFixedWidth(260); // until it is shown, when it fits its longest name (fitList())
    QString group;
    for (const ReportInfo &info : reportList()) {
        if (info.group != group) {
            group = info.group;
            QListWidgetItem *header = new QListWidgetItem(group);
            header->setFont(ui::themeFont(ui::FontStyle::Heading, ui::FontSize::Normal));
            header->setFlags(Qt::ItemIsEnabled);
            m_list->addItem(header);
        }
        QListWidgetItem *item = new QListWidgetItem(QStringLiteral("%1  %2").arg(info.code, info.title));
        item->setData(RoleReport, int(info.id));
        m_list->addItem(item);
    }
    body->addWidget(m_list);

    QVBoxLayout *right = new QVBoxLayout;
    m_title = ui::headingLabel(QString());
    m_title->setObjectName(QStringLiteral("reportTitle"));
    right->addWidget(m_title);

    const QDate today = localToday(services.clock());
    m_periodRow = new QWidget;
    QHBoxLayout *periodLayout = new QHBoxLayout(m_periodRow);
    periodLayout->setContentsMargins(0, 0, 0, 0);
    m_preset = new QComboBox;
    m_preset->setObjectName(QStringLiteral("period"));
    for (PeriodPreset preset : { PeriodPreset::Today, PeriodPreset::ThisWeek, PeriodPreset::ThisMonth,
                                 PeriodPreset::LastMonth, PeriodPreset::ThisYear, PeriodPreset::Custom })
        m_preset->addItem(presetName(preset), int(preset));
    ui::selectData(m_preset, int(PeriodPreset::ThisMonth));
    m_from = ui::dateEdit(today);
    m_from->setObjectName(QStringLiteral("from"));
    m_to = ui::dateEdit(today);
    m_to->setObjectName(QStringLiteral("to"));
    m_grouping = new QComboBox;
    m_grouping->setObjectName(QStringLiteral("grouping"));
    for (Grouping g : { Grouping::Day, Grouping::Week, Grouping::Month })
        m_grouping->addItem(groupingName(g), int(g));
    m_groupingLabel = ui::plainLabel(T("reportspage.trend"));
    periodLayout->addWidget(ui::plainLabel(T("reportspage.period")));
    periodLayout->addWidget(m_preset);
    periodLayout->addWidget(ui::plainLabel(T("reportspage.from")));
    periodLayout->addWidget(m_from);
    periodLayout->addWidget(ui::plainLabel(T("reportspage.to")));
    periodLayout->addWidget(m_to);
    periodLayout->addWidget(m_groupingLabel);
    periodLayout->addWidget(m_grouping);
    periodLayout->addStretch(1);
    right->addWidget(m_periodRow);

    QHBoxLayout *options = new QHBoxLayout;
    // Every amount in one of the three currencies, converted at the rate; no customer is left out.
    m_currency = new QButtonGroup(this);
    m_currency->setExclusive(true);
    options->addWidget(ui::plainLabel(T("reportspage.amounts_in")));
    static const char *const currencyNames[3] = { "currencyA", "currencyB", "currencyC" };
    for (int i = 0; i < 3; ++i) {
        m_currencyButtons[i] = new QPushButton;
        m_currencyButtons[i]->setObjectName(QLatin1String(currencyNames[i]));
        m_currencyButtons[i]->setCheckable(true);
        m_currencyButtons[i]->setAutoDefault(false);
        ui::setCurrencyPlace(m_currencyButtons[i], i);
        m_currency->addButton(m_currencyButtons[i], i);
        options->addWidget(m_currencyButtons[i]);
    }
    m_currencyButtons[0]->setChecked(true);
    options->addSpacing(16);
    m_ingredientLabel = ui::plainLabel(T("reportspage.ingredient"));
    m_ingredient = new QComboBox;
    m_ingredient->setObjectName(QStringLiteral("ingredient"));
    m_supplierLabel = ui::plainLabel(T("reportspage.supplier"));
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplier"));
    m_customerLabel = ui::plainLabel(T("reportspage.customer"));
    m_customer = new QComboBox;
    m_customer->setObjectName(QStringLiteral("customer"));
    m_byLocation = new QCheckBox(T("reportspage.by_storage_location"));
    m_byLocation->setObjectName(QStringLiteral("byLocation"));
    options->addWidget(m_ingredientLabel);
    options->addWidget(m_ingredient);
    options->addWidget(m_supplierLabel);
    options->addWidget(m_supplier);
    options->addWidget(m_customerLabel);
    options->addWidget(m_customer);
    options->addWidget(m_byLocation);
    options->addStretch(1);
    right->addLayout(options);

    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    m_summary->setWordWrap(true);
    right->addWidget(m_summary);
    m_chart = new ChartView;
    m_chart->setMinimumHeight(200);
    right->addWidget(m_chart);

    QScrollArea *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_sections = new QWidget;
    m_sectionsLayout = new QVBoxLayout(m_sections);
    m_sectionsLayout->setContentsMargins(0, 0, 0, 0);
    scroll->setWidget(m_sections);
    right->addWidget(scroll, 1);
    m_notes = ui::plainLabel();
    m_notes->setObjectName(QStringLiteral("notes"));
    m_notes->setWordWrap(true);
    right->addWidget(m_notes);

    QHBoxLayout *buttons = new QHBoxLayout;
    m_message = ui::messageLabel();
    buttons->addWidget(m_message, 1);
    QPushButton *printButton = new QPushButton(T("reportspage.print"));
    printButton->setObjectName(QStringLiteral("print"));
    QPushButton *pdfButton = new QPushButton(T("reportspage.save_pdf"));
    pdfButton->setObjectName(QStringLiteral("savePdf"));
    QPushButton *csvButton = new QPushButton(T("reportspage.export_csv"));
    csvButton->setObjectName(QStringLiteral("saveCsv"));
    buttons->addWidget(printButton);
    buttons->addWidget(pdfButton);
    buttons->addWidget(csvButton);
    right->addLayout(buttons);
    body->addLayout(right, 1);
    outer->addLayout(body, 1);

    connect(m_list, &QListWidget::currentRowChanged, this, &ReportsPage::reportChosen);
    connect(m_preset, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &ReportsPage::presetChosen);
    connect(m_from, &QDateEdit::dateChanged, this, &ReportsPage::runReport);
    connect(m_to, &QDateEdit::dateChanged, this, &ReportsPage::runReport);
    connect(m_grouping, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &ReportsPage::runReport);
    connect(m_ingredient, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &ReportsPage::runReport);
    connect(m_supplier, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &ReportsPage::runReport);
    connect(m_customer, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &ReportsPage::runReport);
    connect(m_byLocation, &QCheckBox::toggled, this, &ReportsPage::runReport);
    connect(m_currency, static_cast<void (QButtonGroup::*)(int)>(&QButtonGroup::buttonClicked), this,
            [this](int) { runReport(); });
    connect(printButton, &QPushButton::clicked, this, &ReportsPage::print);
    connect(pdfButton, &QPushButton::clicked, this, &ReportsPage::savePdf);
    connect(csvButton, &QPushButton::clicked, this, &ReportsPage::saveCsv);

    fillPickers();
    m_loading = false;
    presetChosen();
    selectReport(ReportId::SalesSummary);
}

void ReportsPage::fillPickers()
{
    try {
        for (int i = 0; i < 3; ++i) {
            const Currency c = m_services.currencies().atPlace(i);
            m_currencyButtons[i]->setText(c.name);
            m_currencyButtons[i]->setVisible(c.isValid());
        }
        if (!m_currency->checkedButton() || !m_currency->checkedButton()->isVisibleTo(this))
            m_currencyButtons[0]->setChecked(true);
        ui::fillIngredients(m_ingredient, m_services.ingredients(), m_ingredient->currentData().toLongLong(),
                            T("reportspage.choose"));
        ui::fillSuppliers(m_supplier, m_services.suppliers(), m_supplier->currentData().toLongLong(), T("reportspage.choose"));
        const qint64 customer = m_customer->currentData().toLongLong();
        const QSignalBlocker blocker(m_customer);
        m_customer->clear();
        m_customer->addItem(T("reportspage.choose"), 0);
        // Inactive customers too: their statements are still wanted.
        for (const Customer &c : m_services.customers().customers(true))
            m_customer->addItem(c.active ? c.label() : T("reportspage.inactive_customer").arg(c.label()), c.id);
        ui::selectData(m_customer, customer);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void ReportsPage::fitList()
{
    const int width = m_list->sizeHintForColumn(0) + 2 * m_list->frameWidth()
        + m_list->verticalScrollBar()->sizeHint().width() + 12;
    m_list->setFixedWidth(qBound(240, width, 440));
}

void ReportsPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    fitList();
    refresh();
}

void ReportsPage::refresh()
{
    m_loading = true;
    fillPickers();
    m_loading = false;
    presetChosen();
}

bool ReportsPage::selectReport(ReportId id)
{
    for (int row = 0; row < m_list->count(); ++row) {
        const QVariant data = m_list->item(row)->data(RoleReport);
        if (data.isValid() && data.toInt() == int(id)) {
            m_list->setCurrentRow(row);
            reportChosen();
            return true;
        }
    }
    return false;
}

ReportId ReportsPage::currentReport() const
{
    QListWidgetItem *item = m_list->currentItem();
    if (!item || !item->data(RoleReport).isValid())
        return ReportId::SalesSummary;
    return ReportId(item->data(RoleReport).toInt());
}

void ReportsPage::setPeriod(PeriodPreset preset)
{
    ui::selectData(m_preset, int(preset));
    presetChosen();
}

void ReportsPage::setCustomPeriod(const QDate &from, const QDate &to)
{
    m_loading = true;
    ui::selectData(m_preset, int(PeriodPreset::Custom));
    m_from->setEnabled(true);
    m_to->setEnabled(true);
    m_from->setDate(from);
    m_to->setDate(to);
    m_loading = false;
    runReport();
}

void ReportsPage::setGrouping(Grouping grouping)
{
    ui::selectData(m_grouping, int(grouping));
}

void ReportsPage::setIngredient(qint64 id)
{
    ui::selectData(m_ingredient, id);
    runReport();
}

void ReportsPage::setSupplier(qint64 id)
{
    ui::selectData(m_supplier, id);
    runReport();
}

void ReportsPage::setCustomer(qint64 id)
{
    ui::selectData(m_customer, id);
    runReport();
}

void ReportsPage::setCurrency(int place)
{
    if (place < 0 || place > 2)
        return;
    m_currencyButtons[place]->setChecked(true);
    runReport();
}

int ReportsPage::currency() const
{
    return qMax(0, m_currency->checkedId());
}

void ReportsPage::reportChosen()
{
    QListWidgetItem *item = m_list->currentItem();
    if (!item || !item->data(RoleReport).isValid())
        return;
    const ReportInfo info = reportInfo(ReportId(item->data(RoleReport).toInt()));
    m_title->setText(QStringLiteral("%1 %2").arg(info.code, info.title));
    m_periodRow->setVisible(info.usesPeriod);
    m_grouping->setVisible(info.usesGrouping);
    m_groupingLabel->setVisible(info.usesGrouping);
    m_ingredient->setVisible(info.usesIngredient);
    m_ingredientLabel->setVisible(info.usesIngredient);
    m_supplier->setVisible(info.usesSupplier);
    m_supplierLabel->setVisible(info.usesSupplier);
    m_customer->setVisible(info.usesCustomer);
    m_customerLabel->setVisible(info.usesCustomer);
    m_byLocation->setVisible(info.usesLocation);
    runReport();
}

void ReportsPage::presetChosen()
{
    const PeriodPreset preset = PeriodPreset(m_preset->currentData().toInt());
    const bool custom = preset == PeriodPreset::Custom;
    m_from->setEnabled(custom);
    m_to->setEnabled(custom);
    if (!custom) {
        const ReportPeriod p = presetPeriod(preset, localToday(m_services.clock()));
        const bool wasLoading = m_loading;
        m_loading = true;
        m_from->setDate(p.from);
        m_to->setDate(p.to);
        m_loading = wasLoading;
    }
    runReport();
}

void ReportsPage::runReport()
{
    if (m_loading)
        return;
    ReportOptions o;
    o.period.from = m_from->date();
    o.period.to = m_to->date();
    o.grouping = Grouping(m_grouping->currentData().toInt());
    o.ingredientId = m_ingredient->currentData().toLongLong();
    o.supplierId = m_supplier->currentData().toLongLong();
    o.customerId = m_customer->currentData().toLongLong();
    o.byLocation = m_byLocation->isChecked();
    o.currency = currency();
    ui::setMessage(m_message, QString());
    try {
        ui::BusyCursor busy;
        m_report = m_services.reports().run(currentReport(), o);
    } catch (const Error &e) {
        m_report = Report();
        ui::setMessage(m_message, e.message());
    }
    showReport();
}

void ReportsPage::showReport()
{
    m_summary->setText(m_report.summary.join(QLatin1Char('\n')));
    m_chart->setChart(m_report.chart);
    m_chart->setVisible(m_report.chart.kind != ReportChart::None);
    ui::showReportSections(m_sectionsLayout, m_report);
    m_notes->setText(m_report.notes.join(QLatin1Char('\n')));
}

QString ReportsPage::restaurantName() const
{
    try {
        return m_services.settings().restaurantName();
    } catch (const Error &) {
    }
    return QString();
}

bool ReportsPage::exportCsv(const QString &path, QString *error) const
{
    return ui::writeReportCsv(m_report, path, error);
}

bool ReportsPage::exportPdf(const QString &path, QString *error) const
{
    return ui::writeReportPdf(m_report, restaurantName(), path, error);
}

void ReportsPage::print()
{
    ui::printReport(m_report, restaurantName(), this);
}

void ReportsPage::savePdf()
{
    const QString path = QFileDialog::getSaveFileName(this, T("reportspage.save_report"),
                                                      QDir::home().filePath(ui::reportFileStem(m_report) + QStringLiteral(".pdf")),
                                                      T("reportspage.pdf_files_pdf"));
    if (path.isEmpty())
        return;
    QString error;
    if (exportPdf(path, &error))
        ui::setMessage(m_message, T("reportspage.saved").arg(QDir::toNativeSeparators(path)), false);
    else
        ui::setMessage(m_message, T("reportspage.pdf_can_t_be_saved").arg(error));
}

void ReportsPage::saveCsv()
{
    const QString path = QFileDialog::getSaveFileName(this, T("reportspage.export_report"),
                                                      QDir::home().filePath(ui::reportFileStem(m_report) + QStringLiteral(".csv")),
                                                      T("reportspage.csv_files_csv"));
    if (path.isEmpty())
        return;
    QString error;
    if (exportCsv(path, &error))
        ui::setMessage(m_message, T("reportspage.saved").arg(QDir::toNativeSeparators(path)), false);
    else
        ui::setMessage(m_message, T("reportspage.csv_file_can_t_be").arg(error));
}

} // namespace rm
