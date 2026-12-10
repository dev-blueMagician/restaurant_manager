#include "customerspage.h"
#include "texts.h"

#include "bills.h"
#include "clock.h"
#include "currencies.h"
#include "currencyui.h"
#include "customers.h"
#include "error.h"
#include "reportview.h"
#include "services.h"
#include "settings.h"
#include "theme.h"
#include "uihelpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QTableView>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rm {

namespace {

QPushButton *button(const QString &text, const char *name)
{
    QPushButton *b = new QPushButton(text);
    b->setObjectName(QLatin1String(name));
    b->setAutoDefault(false);
    return b;
}

QPlainTextEdit *textBox(const QString &text, const char *name)
{
    QPlainTextEdit *box = new QPlainTextEdit(text);
    box->setObjectName(QLatin1String(name));
    box->setTabChangesFocus(true);
    box->setMaximumHeight(70);
    return box;
}

} // namespace

// --- CustomerDialog ---

CustomerDialog::CustomerDialog(Services &services, qint64 id, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_id(id)
{
    ui::prepareDialog(this);
    setObjectName(QStringLiteral("customerDialog"));
    Customer c;
    if (id != 0) {
        try {
            c = services.customers().customer(id);
        } catch (const Error &) {
        }
    }
    setWindowTitle(id == 0 ? T("customerspage.new_customer_title") : T("customerspage.edit_customer_title").arg(c.name));
    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_name = new QLineEdit(c.name);
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setMaxLength(100);
    form->addRow(T("customerspage.name"), m_name);
    m_phone = new QLineEdit(c.phone);
    m_phone->setObjectName(QStringLiteral("phone"));
    m_phone->setMaxLength(50);
    form->addRow(T("customerspage.phone"), m_phone);
    m_contact = textBox(c.contact, "contact");
    m_contact->setPlaceholderText(T("customerspage.contact_hint"));
    form->addRow(T("customerspage.other_contact"), m_contact);
    m_note = textBox(c.note, "note");
    form->addRow(T("customerspage.note"), m_note);
    layout->addLayout(form);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("save"));
    connect(buttons, &QDialogButtonBox::accepted, this, &CustomerDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    resize(460, sizeHint().height());
}

void CustomerDialog::save()
{
    Customer c;
    c.id = m_id;
    c.name = m_name->text();
    c.phone = m_phone->text();
    c.contact = m_contact->toPlainText();
    c.note = m_note->toPlainText();
    try {
        if (m_id == 0)
            m_id = m_services.customers().add(c);
        else
            m_services.customers().update(c);
        accept();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        m_name->setFocus();
    }
}

// --- CustomerPaymentDialog ---

CustomerPaymentDialog::CustomerPaymentDialog(Services &services, qint64 customerId, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_customerId(customerId)
    , m_paymentId(0)
{
    ui::prepareDialog(this);
    setObjectName(QStringLiteral("customerPaymentDialog"));
    Customer customer;
    Currency currencies[3];
    try {
        customer = services.customers().customer(customerId);
        for (int i = 0; i < 3; ++i)
            currencies[i] = services.currencies().atPlace(i);
    } catch (const Error &) {
    }
    setWindowTitle(T("customerspage.payment_from").arg(customer.label()));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(ui::titleLabel(T("customerspage.payment_from").arg(customer.label())));
    QFormLayout *form = new QFormLayout;
    m_date = ui::dateEdit(localToday(services.clock()));
    m_date->setObjectName(QStringLiteral("paymentDate"));
    m_date->setMaximumDate(localToday(services.clock()));
    form->addRow(T("customerspage.date"), m_date);
    // Any mix of the three currencies.
    QHBoxLayout *amounts = new QHBoxLayout;
    static const char *const amountNames[3] = { "amountA", "amountB", "amountC" };
    for (int i = 0; i < 3; ++i) {
        m_amount[i] = new QLineEdit;
        m_amount[i]->setObjectName(QLatin1String(amountNames[i]));
        m_amount[i]->setPlaceholderText(QStringLiteral("0"));
        if (!currencies[i].isValid()) {
            m_amount[i]->hide();
            continue;
        }
        if (i > 0)
            amounts->addSpacing(12);
        amounts->addWidget(ui::currencyLabel(i, currencies[i].name));
        amounts->addWidget(m_amount[i], 1);
    }
    form->addRow(T("customerspage.amount_paid"), amounts);
    m_method = new QComboBox;
    m_method->setObjectName(QStringLiteral("method"));
    for (PaymentMethod method : paymentMethods())
        m_method->addItem(paymentMethodName(method), int(method));
    ui::selectData(m_method, int(PaymentMethod::Cash));
    form->addRow(T("customerspage.method"), m_method);
    m_note = new QLineEdit;
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setMaxLength(500);
    form->addRow(T("customerspage.note"), m_note);
    layout->addLayout(form);

    layout->addWidget(ui::plainLabel(T("customerspage.bills_it_pays")));
    m_bills = new QTableWidget(0, 4);
    m_bills->setObjectName(QStringLiteral("billsToPay"));
    m_bills->setHorizontalHeaderLabels(QStringList() << T("customerspage.pay_this") << T("customerspage.bill")
                                                     << T("customerspage.still_owed") << T("customerspage.this_payment"));
    m_bills->verticalHeader()->setVisible(false);
    m_bills->horizontalHeader()->setStretchLastSection(true);
    m_bills->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui::colorMoney(m_bills, services.currencies());
    try {
        for (const Bill &b : services.bills().customerBills(customerId, true)) {
            const int row = m_bills->rowCount();
            m_bills->insertRow(row);
            QTableWidgetItem *tick = new QTableWidgetItem;
            tick->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
            tick->setCheckState(Qt::Unchecked);
            tick->setData(Qt::UserRole, b.id);
            m_bills->setItem(row, 0, tick);
            m_bills->setItem(row, 1, new QTableWidgetItem(T("customerspage.bill_on").arg(b.number).arg(toDateText(b.date))));
            const BillDue due = b.due();
            m_bills->setItem(row, 2, new QTableWidgetItem(services.currencies().bothNative(due.a, due.b, due.c)));
            m_bills->setItem(row, 3, new QTableWidgetItem);
        }
    } catch (const Error &e) {
        Q_UNUSED(e)
    }
    m_bills->resizeColumnsToContents();
    layout->addWidget(m_bills, 1);
    QLabel *hint = ui::hintLabel(T("customerspage.oldest_first_hint"));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    m_preview = ui::titleLabel(QString());
    m_preview->setObjectName(QStringLiteral("preview"));
    m_preview->setWordWrap(true);
    layout->addWidget(m_preview);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("save"));
    connect(buttons, &QDialogButtonBox::accepted, this, &CustomerPaymentDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    for (QLineEdit *amount : m_amount)
        connect(amount, &QLineEdit::textChanged, this, &CustomerPaymentDialog::updatePreview);
    connect(m_bills, &QTableWidget::itemChanged, this, &CustomerPaymentDialog::updatePreview);
    updatePreview();
    resize(620, 480);
}

QString CustomerPaymentDialog::previewText() const
{
    return ui::moneyText(m_preview);
}

bool CustomerPaymentDialog::readAmounts(CustomerPaymentInput *in) const
{
    qint64 *const amounts[3] = { &in->amountA, &in->amountB, &in->amountC };
    try {
        for (int i = 0; i < 3; ++i) {
            *amounts[i] = 0;
            const QString text = m_amount[i]->text().trimmed();
            if (text.isEmpty())
                continue;
            const Currency c = m_services.currencies().atPlace(i);
            if (!c.isValid() || !parseMoney(text, c, amounts[i]) || *amounts[i] < 0)
                return false;
        }
    } catch (const Error &) {
        return false;
    }
    return true;
}

QList<qint64> CustomerPaymentDialog::chosenBills() const
{
    QList<qint64> ids;
    for (int row = 0; row < m_bills->rowCount(); ++row) {
        if (m_bills->item(row, 0)->checkState() == Qt::Checked)
            ids << m_bills->item(row, 0)->data(Qt::UserRole).toLongLong();
    }
    return ids;
}

void CustomerPaymentDialog::updatePreview()
{
    CustomerPaymentInput in;
    in.customerId = m_customerId;
    in.billIds = chosenBills();
    if (!readAmounts(&in)) {
        ui::setMoneyText(m_preview, T("customerspage.check_amounts"), m_services.currencies());
        return;
    }
    try {
        qint64 leftA = 0, leftB = 0, leftC = 0;
        const QList<CustomerAllocation> plan = m_services.customers().plan(in, &leftA, &leftB, &leftC);
        const QSignalBlocker blocker(m_bills);
        for (int row = 0; row < m_bills->rowCount(); ++row) {
            const qint64 id = m_bills->item(row, 0)->data(Qt::UserRole).toLongLong();
            QString text;
            for (const CustomerAllocation &a : plan) {
                if (a.billId == id)
                    text = m_services.currencies().bothNative(a.amountA, a.amountB, a.amountC);
            }
            m_bills->item(row, 3)->setText(text);
        }
        m_bills->resizeColumnsToContents();
        ui::setMoneyText(m_preview,
                         leftA == 0 && leftB == 0 && leftC == 0
                             ? T("customerspage.nothing_left_as_credit")
                             : T("customerspage.left_as_credit").arg(m_services.currencies().bothNative(leftA, leftB, leftC)),
                         m_services.currencies());
    } catch (const Error &e) {
        ui::setMoneyText(m_preview, e.message(), m_services.currencies());
    }
}

void CustomerPaymentDialog::save()
{
    CustomerPaymentInput in;
    in.customerId = m_customerId;
    in.date = m_date->date();
    in.method = PaymentMethod(m_method->currentData().toInt());
    in.note = m_note->text();
    in.billIds = chosenBills();
    if (!readAmounts(&in)) {
        ui::setMessage(m_message, T("customerspage.check_amounts"));
        m_amount[0]->setFocus();
        return;
    }
    try {
        m_paymentId = m_services.customers().takePayment(in);
        accept();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

// --- StatementDialog ---

StatementDialog::StatementDialog(Services &services, qint64 customerId, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_customerId(customerId)
{
    ui::prepareDialog(this);
    setObjectName(QStringLiteral("statementDialog"));
    setWindowTitle(T("customerspage.statement_title"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *period = new QHBoxLayout;
    const QDate today = localToday(services.clock());
    m_from = ui::dateEdit(QDate(today.year(), 1, 1));
    m_from->setObjectName(QStringLiteral("from"));
    m_to = ui::dateEdit(today);
    m_to->setObjectName(QStringLiteral("to"));
    period->addWidget(ui::plainLabel(T("customerspage.from")));
    period->addWidget(m_from);
    period->addWidget(ui::plainLabel(T("customerspage.to")));
    period->addWidget(m_to);
    period->addStretch(1);
    layout->addLayout(period);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    m_summary->setWordWrap(true);
    layout->addWidget(m_summary);
    QScrollArea *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    QWidget *sections = new QWidget;
    m_sections = new QVBoxLayout(sections);
    m_sections->setContentsMargins(0, 0, 0, 0);
    scroll->setWidget(sections);
    layout->addWidget(scroll, 1);
    m_notes = ui::hintLabel(QString());
    m_notes->setWordWrap(true);
    layout->addWidget(m_notes);
    QHBoxLayout *buttons = new QHBoxLayout;
    m_message = ui::messageLabel();
    buttons->addWidget(m_message, 1);
    QPushButton *printButton = button(T("customerspage.print"), "print");
    QPushButton *pdfButton = button(T("customerspage.save_pdf"), "savePdf");
    QPushButton *csvButton = button(T("customerspage.export_csv"), "saveCsv");
    QPushButton *closeButton = button(T("customerspage.close"), "close");
    buttons->addWidget(printButton);
    buttons->addWidget(pdfButton);
    buttons->addWidget(csvButton);
    buttons->addWidget(closeButton);
    layout->addLayout(buttons);

    connect(m_from, &QDateEdit::dateChanged, this, &StatementDialog::refresh);
    connect(m_to, &QDateEdit::dateChanged, this, &StatementDialog::refresh);
    connect(printButton, &QPushButton::clicked, this, &StatementDialog::print);
    connect(pdfButton, &QPushButton::clicked, this, &StatementDialog::savePdf);
    connect(csvButton, &QPushButton::clicked, this, &StatementDialog::saveCsv);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::accept);
    refresh();
    resize(900, 560);
}

void StatementDialog::setPeriod(const QDate &from, const QDate &to)
{
    const QSignalBlocker a(m_from);
    const QSignalBlocker b(m_to);
    m_from->setDate(from);
    m_to->setDate(to);
    refresh();
}

void StatementDialog::refresh()
{
    ReportOptions o;
    o.period.from = m_from->date();
    o.period.to = m_to->date();
    o.customerId = m_customerId;
    try {
        m_report = m_services.reports().run(ReportId::CustomerStatement, o);
        ui::setMessage(m_message, QString());
    } catch (const Error &e) {
        m_report = Report();
        ui::setMessage(m_message, e.message());
    }
    setWindowTitle(m_report.title.isEmpty() ? T("customerspage.statement_title")
                                            : QStringLiteral("%1 - %2").arg(m_report.title, m_report.subtitle));
    m_summary->setText(m_report.summary.join(QLatin1Char('\n')));
    ui::showReportSections(m_sections, m_report);
    m_notes->setText(m_report.notes.join(QLatin1Char('\n')));
}

QString StatementDialog::restaurantName() const
{
    try {
        return m_services.settings().restaurantName();
    } catch (const Error &) {
    }
    return QString();
}

void StatementDialog::print()
{
    ui::printReport(m_report, restaurantName(), this);
}

void StatementDialog::savePdf()
{
    const QString path = QFileDialog::getSaveFileName(this, T("reportspage.save_report"),
                                                      QDir::home().filePath(ui::reportFileStem(m_report) + QStringLiteral(".pdf")),
                                                      T("reportspage.pdf_files_pdf"));
    if (path.isEmpty())
        return;
    QString error;
    if (ui::writeReportPdf(m_report, restaurantName(), path, &error))
        ui::setMessage(m_message, T("reportspage.saved").arg(QDir::toNativeSeparators(path)), false);
    else
        ui::setMessage(m_message, T("reportspage.pdf_can_t_be_saved").arg(error));
}

void StatementDialog::saveCsv()
{
    const QString path = QFileDialog::getSaveFileName(this, T("reportspage.export_report"),
                                                      QDir::home().filePath(ui::reportFileStem(m_report) + QStringLiteral(".csv")),
                                                      T("reportspage.csv_files_csv"));
    if (path.isEmpty())
        return;
    QString error;
    if (ui::writeReportCsv(m_report, path, &error))
        ui::setMessage(m_message, T("reportspage.saved").arg(QDir::toNativeSeparators(path)), false);
    else
        ui::setMessage(m_message, T("reportspage.csv_file_can_t_be").arg(error));
}

// --- CustomersPage ---

CustomersPage::CustomersPage(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("customersPage"));
    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 12, 12, 12);
    QHBoxLayout *top = new QHBoxLayout;
    top->addWidget(ui::headingLabel(T("customerspage.customers")));
    top->addStretch(1);
    m_filter = new QLineEdit;
    m_filter->setObjectName(QStringLiteral("customerFilter"));
    m_filter->setPlaceholderText(T("customerspage.search"));
    m_filter->setClearButtonEnabled(true);
    top->addWidget(m_filter);
    m_showInactive = new QCheckBox(T("customerspage.show_inactive"));
    m_showInactive->setObjectName(QStringLiteral("showInactive"));
    top->addWidget(m_showInactive);
    outer->addLayout(top);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("customersTable"));
    m_model = new QStandardItemModel(0, 6, m_table);
    m_model->setHorizontalHeaderLabels(QStringList() << T("customerspage.name") << T("customerspage.phone")
                                                     << T("customerspage.owes") << T("customerspage.credit")
                                                     << T("customerspage.oldest_unpaid") << T("customerspage.status"));
    m_table->setModel(m_model);
    ui::colorMoney(m_table, m_services.currencies());
    outer->addWidget(m_table, 2);

    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *newButton = button(T("customerspage.new_customer"), "newCustomer");
    QPushButton *editButton = button(T("customerspage.edit"), "editCustomer");
    QPushButton *payButton = button(T("customerspage.take_payment"), "takePayment");
    QPushButton *statementButton = button(T("customerspage.statement"), "statement");
    m_toggle = button(T("customerspage.deactivate"), "toggleCustomer");
    m_toggle->setVisible(services.account().may(QStringLiteral("void_payments")));
    buttons->addWidget(newButton);
    buttons->addWidget(editButton);
    buttons->addWidget(payButton);
    buttons->addWidget(statementButton);
    buttons->addWidget(m_toggle);
    buttons->addStretch(1);
    outer->addLayout(buttons);

    m_detailTitle = ui::titleLabel(QString());
    m_detailTitle->setObjectName(QStringLiteral("detailTitle"));
    outer->addWidget(m_detailTitle);
    QHBoxLayout *details = new QHBoxLayout;
    QVBoxLayout *unpaidColumn = new QVBoxLayout;
    unpaidColumn->addWidget(ui::plainLabel(T("customerspage.unpaid_bills")));
    m_unpaid = ui::tableView();
    m_unpaid->setObjectName(QStringLiteral("unpaidBills"));
    m_unpaidModel = new QStandardItemModel(0, 5, m_unpaid);
    m_unpaidModel->setHorizontalHeaderLabels(QStringList() << T("customerspage.date") << T("customerspage.bill")
                                                           << T("customerspage.place") << T("customerspage.total")
                                                           << T("customerspage.still_owed"));
    m_unpaid->setModel(m_unpaidModel);
    ui::colorMoney(m_unpaid, m_services.currencies());
    unpaidColumn->addWidget(m_unpaid, 1);
    details->addLayout(unpaidColumn, 1);
    QVBoxLayout *paymentsColumn = new QVBoxLayout;
    paymentsColumn->addWidget(ui::plainLabel(T("customerspage.payments")));
    m_payments = ui::tableView();
    m_payments->setObjectName(QStringLiteral("customerPayments"));
    m_paymentsModel = new QStandardItemModel(0, 5, m_payments);
    m_paymentsModel->setHorizontalHeaderLabels(QStringList() << T("customerspage.date") << T("customerspage.amount")
                                                             << T("customerspage.method") << T("customerspage.used_on")
                                                             << T("customerspage.status"));
    m_payments->setModel(m_paymentsModel);
    ui::colorMoney(m_payments, m_services.currencies());
    paymentsColumn->addWidget(m_payments, 1);
    QHBoxLayout *voidRow = new QHBoxLayout;
    m_voidReason = new QLineEdit;
    m_voidReason->setObjectName(QStringLiteral("voidReason"));
    m_voidReason->setPlaceholderText(T("customerspage.void_reason"));
    m_voidReason->setMaxLength(500);
    m_void = button(T("customerspage.void_payment"), "voidPayment");
    voidRow->addWidget(m_voidReason, 1);
    voidRow->addWidget(m_void);
    const bool mayVoid = services.account().may(QStringLiteral("void_payments"));
    m_voidReason->setVisible(mayVoid);
    m_void->setVisible(mayVoid);
    paymentsColumn->addLayout(voidRow);
    details->addLayout(paymentsColumn, 1);
    outer->addLayout(details, 2);
    m_message = ui::messageLabel();
    outer->addWidget(m_message);

    connect(m_filter, &QLineEdit::textChanged, this, &CustomersPage::filterChanged);
    connect(m_showInactive, &QCheckBox::toggled, this, &CustomersPage::refresh);
    // The selection, not the current row (see BillsTab).
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &CustomersPage::customerChosen);
    connect(m_table, &QTableView::doubleClicked, this, &CustomersPage::editCustomer);
    connect(newButton, &QPushButton::clicked, this, &CustomersPage::newCustomer);
    connect(editButton, &QPushButton::clicked, this, &CustomersPage::editCustomer);
    connect(payButton, &QPushButton::clicked, this, &CustomersPage::takePayment);
    connect(statementButton, &QPushButton::clicked, this, &CustomersPage::showStatement);
    connect(m_toggle, &QPushButton::clicked, this, &CustomersPage::toggleCustomer);
    connect(m_void, &QPushButton::clicked, this, &CustomersPage::voidPayment);
    refresh();
}

void CustomersPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refresh();
}

qint64 CustomersPage::selectedCustomer() const
{
    return ui::selectedId(m_table);
}

bool CustomersPage::selectCustomer(qint64 id)
{
    const bool found = ui::selectId(m_table, id);
    customerChosen();
    return found;
}

void CustomersPage::refresh()
{
    const qint64 keep = selectedCustomer();
    m_model->removeRows(0, m_model->rowCount());
    try {
        const QDate today = localToday(m_services.clock());
        const QColor grey = palette().color(QPalette::Disabled, QPalette::Text);
        for (const CustomerBalance &b : m_services.customers().balances(m_showInactive->isChecked())) {
            QString oldest;
            if (b.oldestUnpaid.isValid())
                oldest = T("customerspage.date_and_age", b.oldestUnpaid.daysTo(today)).arg(toDateText(b.oldestUnpaid));
            QList<QStandardItem *> row;
            row << ui::cell(b.customer.name, false, b.customer.id) << ui::cell(b.customer.phone)
                << ui::cell(b.owes() ? m_services.currencies().bothNative(b.owedA, b.owedB, b.owedC) : QString(), true)
                << ui::cell(b.creditA != 0 || b.creditB != 0 || b.creditC != 0
                                ? m_services.currencies().bothNative(b.creditA, b.creditB, b.creditC)
                                                             : QString(),
                            true)
                << ui::cell(oldest) << ui::cell(b.customer.active ? QString() : T("customerspage.inactive"));
            const bool overdue = b.oldestUnpaid.isValid() && b.oldestUnpaid.daysTo(today) > 30;
            row.at(2)->setForeground(ui::themeColor(overdue ? QStringLiteral("danger") : QStringLiteral("warning")));
            row.at(3)->setForeground(ui::themeColor(QStringLiteral("success")));
            if (overdue)
                row.at(4)->setForeground(ui::themeColor(QStringLiteral("danger")));
            if (!b.customer.active) {
                for (QStandardItem *item : row)
                    item->setForeground(grey);
            }
            m_model->appendRow(row);
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
    filterChanged();
    if (keep != 0)
        ui::selectId(m_table, keep);
    customerChosen();
}

void CustomersPage::filterChanged()
{
    const QString text = m_filter->text().trimmed();
    for (int row = 0; row < m_model->rowCount(); ++row) {
        const bool shown = text.isEmpty() || m_model->item(row, 0)->text().contains(text, Qt::CaseInsensitive)
            || m_model->item(row, 1)->text().contains(text, Qt::CaseInsensitive);
        m_table->setRowHidden(row, !shown);
    }
}

void CustomersPage::customerChosen()
{
    m_unpaidModel->removeRows(0, m_unpaidModel->rowCount());
    m_paymentsModel->removeRows(0, m_paymentsModel->rowCount());
    const qint64 id = selectedCustomer();
    if (id == 0) {
        m_detailTitle->setText(T("customerspage.choose_customer_hint"));
        m_toggle->setText(T("customerspage.deactivate"));
        return;
    }
    try {
        const Customer c = m_services.customers().customer(id);
        m_detailTitle->setText(c.label());
        m_toggle->setText(c.active ? T("customerspage.deactivate") : T("customerspage.activate"));
        for (const Bill &b : m_services.bills().customerBills(id, true)) {
            const BillDue due = b.due();
            m_unpaidModel->appendRow(QList<QStandardItem *>()
                                     << ui::cell(toDateText(b.date), false, b.id) << ui::cell(QString::number(b.number), true)
                                     << ui::cell(b.place())
                                     << ui::cell(m_services.currencies().bothNative(b.totalA, b.totalB, b.totalC), true)
                                     << ui::cell(m_services.currencies().bothNative(due.a, due.b, due.c), true));
        }
        for (const CustomerPayment &p : m_services.customers().payments(id)) {
            QStringList used;
            for (const CustomerAllocation &a : p.allocations)
                used << T("customerspage.bill_on").arg(a.billNumber).arg(toDateText(a.billDate));
            QList<QStandardItem *> row;
            row << ui::cell(toDateText(p.date), false, p.id)
                << ui::cell(m_services.currencies().bothNative(p.amountA, p.amountB, p.amountC), true)
                << ui::cell(paymentMethodName(p.method)) << ui::cell(used.join(QStringLiteral("; ")))
                << ui::cell(p.voided ? T("customerspage.voided_because").arg(p.voidReason) : QString());
            m_paymentsModel->appendRow(row);
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_unpaid->resizeColumnsToContents();
    m_payments->resizeColumnsToContents();
}

void CustomersPage::newCustomer()
{
    CustomerDialog dialog(m_services, 0, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    refresh();
    selectCustomer(dialog.customerId());
    ui::setMessage(m_message, T("customerspage.customer_added"), false);
}

void CustomersPage::editCustomer()
{
    const qint64 id = selectedCustomer();
    if (id == 0) {
        ui::setMessage(m_message, T("customerspage.choose_customer"));
        return;
    }
    CustomerDialog dialog(m_services, id, this);
    if (dialog.exec() == QDialog::Accepted)
        refresh();
}

void CustomersPage::takePayment()
{
    const qint64 id = selectedCustomer();
    if (id == 0) {
        ui::setMessage(m_message, T("customerspage.choose_customer"));
        return;
    }
    CustomerPaymentDialog dialog(m_services, id, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    refresh();
    ui::setMessage(m_message, T("customerspage.payment_saved"), false);
}

void CustomersPage::showStatement()
{
    const qint64 id = selectedCustomer();
    if (id == 0) {
        ui::setMessage(m_message, T("customerspage.choose_customer"));
        return;
    }
    StatementDialog dialog(m_services, id, this);
    dialog.exec();
}

void CustomersPage::toggleCustomer()
{
    const qint64 id = selectedCustomer();
    if (id == 0) {
        ui::setMessage(m_message, T("customerspage.choose_customer"));
        return;
    }
    try {
        const Customer c = m_services.customers().customer(id);
        m_services.customers().setActive(id, !c.active);
        ui::setMessage(m_message, QString());
        refresh();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void CustomersPage::voidPayment()
{
    const qint64 id = ui::selectedId(m_payments);
    if (id == 0) {
        ui::setMessage(m_message, T("customerspage.choose_payment"));
        return;
    }
    if (m_voidReason->text().trimmed().isEmpty()) {
        ui::setMessage(m_message, T("customers.void_reason"));
        m_voidReason->setFocus();
        return;
    }
    if (!ui::confirm(this, T("customerspage.void_question")))
        return;
    try {
        m_services.customers().voidPayment(id, m_voidReason->text());
        m_voidReason->clear();
        refresh();
        ui::setMessage(m_message, T("customerspage.payment_voided"), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

} // namespace rm
