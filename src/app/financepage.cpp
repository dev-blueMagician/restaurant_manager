#include "financepage.h"

#include "clock.h"
#include "currencies.h"
#include "error.h"
#include "expenses.h"
#include "lists.h"
#include "payments.h"
#include "pickers.h"
#include "rateinput.h"
#include "receipts.h"
#include "services.h"
#include "suppliers.h"
#include "uihelpers.h"

#include <QBrush>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QPdfWriter>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRegExp>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTableView>
#include <QTableWidget>
#include <QTextDocument>
#include <QTextStream>
#include <QVBoxLayout>

namespace rm {

namespace {

enum DeliveryColumn { DelNumber, DelInvoice, DelInvoiceDate, DelDue, DelOutstanding, DelPay, DelCount };
const QColor kOverdue(255, 214, 170);
const QColor kVoided(225, 225, 225);

void fillMethods(QComboBox *combo, PaymentMethod select)
{
    for (PaymentMethod method : paymentMethods())
        combo->addItem(paymentMethodName(method), int(method));
    ui::selectData(combo, int(select));
}

QTableWidgetItem *readOnly(const QString &text, bool number = false)
{
    QTableWidgetItem *item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    if (number)
        item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return item;
}

QDate firstOfMonth(const QDate &date)
{
    return QDate(date.year(), date.month(), 1);
}

QString dueText(const Payable &p, const QDate &today)
{
    const int overdue = p.daysOverdue(today);
    if (overdue > 0)
        return PaymentService::tr("Overdue %n day(s)", nullptr, overdue);
    const qint64 days = today.daysTo(p.dueDate);
    if (days == 0)
        return PaymentService::tr("Due today");
    return PaymentService::tr("Due in %n day(s)", nullptr, int(days));
}

} // namespace

// --- PaymentDialog ---

PaymentDialog::PaymentDialog(Services &services, qint64 supplierId, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_paymentId(0)
    , m_loading(true)
    , m_manual(false)
{
    ui::prepareDialog(this);
    setWindowTitle(tr("Pay a supplier"));
    const QDate today = localToday(services.clock());
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *top = new QHBoxLayout;
    QFormLayout *left = new QFormLayout;
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplier"));
    ui::fillSuppliers(m_supplier, services.suppliers(), supplierId);
    left->addRow(tr("&Supplier:"), m_supplier);
    m_date = ui::dateEdit(today);
    m_date->setObjectName(QStringLiteral("date"));
    m_date->setMaximumDate(today);
    left->addRow(tr("&Date paid:"), m_date);
    m_amount = new QLineEdit;
    m_amount->setObjectName(QStringLiteral("amount"));
    m_currency = new QComboBox;
    m_currency->setObjectName(QStringLiteral("currency"));
    QHBoxLayout *amountRow = new QHBoxLayout;
    amountRow->addWidget(m_amount, 1);
    amountRow->addWidget(m_currency);
    left->addRow(tr("&Amount:"), amountRow);
    m_rate = new RateInput(services);
    left->addRow(QString(), m_rate);
    top->addLayout(left, 1);
    QFormLayout *right = new QFormLayout;
    m_method = new QComboBox;
    m_method->setObjectName(QStringLiteral("method"));
    fillMethods(m_method, PaymentMethod::BankTransfer);
    right->addRow(tr("&Method:"), m_method);
    m_reference = new QLineEdit;
    m_reference->setObjectName(QStringLiteral("reference"));
    m_reference->setMaxLength(100);
    m_reference->setPlaceholderText(tr("Transfer or cheque number"));
    right->addRow(tr("&Reference:"), m_reference);
    m_note = new QLineEdit;
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setMaxLength(500);
    right->addRow(tr("&Note:"), m_note);
    top->addLayout(right, 1);
    layout->addLayout(top);

    QGroupBox *box = new QGroupBox(tr("What it pays"));
    QVBoxLayout *boxLayout = new QVBoxLayout(box);
    m_deliveries = new QTableWidget(0, DelCount);
    m_deliveries->setObjectName(QStringLiteral("deliveriesTable"));
    m_deliveries->setHorizontalHeaderLabels(QStringList() << tr("Delivery") << tr("Invoice") << tr("Invoice date")
                                                          << tr("Due") << tr("Still owed") << tr("Pay"));
    m_deliveries->verticalHeader()->setVisible(false);
    m_deliveries->horizontalHeader()->setStretchLastSection(true);
    m_deliveries->setSelectionMode(QAbstractItemView::SingleSelection);
    m_deliveries->setTabKeyNavigation(false);
    boxLayout->addWidget(m_deliveries, 1);
    QHBoxLayout *spreadRow = new QHBoxLayout;
    QPushButton *spread = new QPushButton(tr("Pa&y oldest first"));
    spread->setObjectName(QStringLiteral("spread"));
    spreadRow->addWidget(spread);
    spreadRow->addStretch(1);
    boxLayout->addLayout(spreadRow);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    m_summary->setWordWrap(true);
    boxLayout->addWidget(m_summary);
    layout->addWidget(box, 1);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("save"));
    connect(buttons, &QDialogButtonBox::accepted, this, &PaymentDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(m_supplier, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &PaymentDialog::supplierChanged);
    connect(m_currency, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &PaymentDialog::currencyChanged);
    connect(m_date, &QDateEdit::dateChanged, this, [this]() {
        m_rate->update(m_currency->currentData().toString(), m_date->date());
    });
    connect(m_amount, &QLineEdit::textChanged, this, &PaymentDialog::amountChanged);
    connect(m_deliveries, &QTableWidget::itemChanged, this, &PaymentDialog::allocationEdited);
    connect(spread, &QPushButton::clicked, this, &PaymentDialog::spreadOldestFirst);
    m_loading = false;
    supplierChanged();
    resize(820, 560);
}

void PaymentDialog::supplierChanged()
{
    const qint64 id = m_supplier->currentData().toLongLong();
    QString currency;
    try {
        if (id != 0)
            currency = m_services.suppliers().get(id).currency;
        ui::fillCurrencies(m_currency, m_services.currencies(), currency);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    currencyChanged();
}

void PaymentDialog::currencyChanged()
{
    m_rate->update(m_currency->currentData().toString(), m_date->date());
    m_manual = false;
    fillDeliveries();
}

void PaymentDialog::fillDeliveries()
{
    m_loading = true;
    m_deliveries->setRowCount(0);
    try {
        const qint64 supplierId = m_supplier->currentData().toLongLong();
        const Currency currency = m_services.currencies().find(m_currency->currentData().toString());
        const QDate today = localToday(m_services.clock());
        if (supplierId != 0 && currency.isValid()) {
            for (const Payable &p : m_services.payments().payables(supplierId, currency.code)) {
                const int row = m_deliveries->rowCount();
                m_deliveries->insertRow(row);
                QTableWidgetItem *number = readOnly(p.number);
                number->setData(Qt::UserRole, p.receiptId);
                number->setData(Qt::UserRole + 1, p.outstanding);
                m_deliveries->setItem(row, DelNumber, number);
                m_deliveries->setItem(row, DelInvoice, readOnly(p.invoiceNumber));
                m_deliveries->setItem(row, DelInvoiceDate, readOnly(toDateText(p.invoiceDate)));
                QTableWidgetItem *due = readOnly(tr("%1 (%2)").arg(toDateText(p.dueDate), dueText(p, today)));
                if (p.daysOverdue(today) > 0)
                    due->setBackground(kOverdue);
                m_deliveries->setItem(row, DelDue, due);
                m_deliveries->setItem(row, DelOutstanding, readOnly(formatAmount(p.outstanding, currency), true));
                QTableWidgetItem *pay = new QTableWidgetItem;
                pay->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
                m_deliveries->setItem(row, DelPay, pay);
            }
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_deliveries->resizeColumnsToContents();
    m_loading = false;
    if (!m_manual)
        spreadOldestFirst();
    updateSummary();
}

bool PaymentDialog::readAmount(qint64 *amount) const
{
    const Currency currency = m_services.currencies().find(m_currency->currentData().toString());
    return currency.isValid() && parseMoney(m_amount->text(), currency, amount) && *amount > 0;
}

void PaymentDialog::amountChanged()
{
    if (!m_manual)
        spreadOldestFirst();
    updateSummary();
}

void PaymentDialog::spreadOldestFirst()
{
    qint64 left = 0;
    if (!readAmount(&left))
        left = 0;
    const Currency currency = m_services.currencies().find(m_currency->currentData().toString());
    m_loading = true;
    for (int row = 0; row < m_deliveries->rowCount(); ++row) {
        const qint64 outstanding = m_deliveries->item(row, DelNumber)->data(Qt::UserRole + 1).toLongLong();
        const qint64 pay = qMin(left, outstanding);
        left -= pay;
        m_deliveries->item(row, DelPay)->setText(pay > 0 ? formatAmount(pay, currency) : QString());
    }
    m_loading = false;
    m_manual = false;
    updateSummary();
}

void PaymentDialog::allocationEdited(QTableWidgetItem *item)
{
    if (m_loading || item->column() != DelPay)
        return;
    m_manual = true;
    updateSummary();
}

void PaymentDialog::updateSummary()
{
    const Currency currency = m_services.currencies().find(m_currency->currentData().toString());
    if (!currency.isValid()) {
        m_summary->clear();
        return;
    }
    qint64 amount = 0;
    readAmount(&amount);
    qint64 allocated = 0;
    bool valid = true;
    for (int row = 0; row < m_deliveries->rowCount(); ++row) {
        const QString text = m_deliveries->item(row, DelPay)->text().trimmed();
        qint64 pay = 0;
        if (!text.isEmpty() && (!parseMoney(text, currency, &pay) || pay < 0))
            valid = false;
        else
            allocated += pay;
    }
    QStringList parts;
    if (m_deliveries->rowCount() == 0)
        parts << tr("Nothing is owed to this supplier in %1.").arg(currency.code);
    parts << tr("Paid against deliveries: %1.").arg(formatMoney(allocated, currency, MoneyLabel::Code));
    if (amount - allocated > 0)
        parts << tr("Left as credit with the supplier: %1.").arg(formatMoney(amount - allocated, currency, MoneyLabel::Code));
    else if (amount - allocated < 0)
        parts << tr("That is %1 more than the payment.").arg(formatMoney(allocated - amount, currency, MoneyLabel::Code));
    try {
        const qint64 credit =
            m_services.payments().availableCredit(m_supplier->currentData().toLongLong(), currency.code);
        if (credit > 0)
            parts << tr("Credit already held: %1.").arg(formatMoney(credit, currency, MoneyLabel::Code));
    } catch (const Error &) {
    }
    if (!valid)
        parts << tr("Some amounts in the Pay column aren't amounts.");
    m_summary->setText(parts.join(QLatin1Char(' ')));
}

bool PaymentDialog::setAllocation(qint64 receiptId, const QString &amount)
{
    for (int row = 0; row < m_deliveries->rowCount(); ++row) {
        if (m_deliveries->item(row, DelNumber)->data(Qt::UserRole).toLongLong() == receiptId) {
            m_deliveries->item(row, DelPay)->setText(amount);
            return true;
        }
    }
    return false;
}

QString PaymentDialog::summaryText() const
{
    return m_summary->text();
}

void PaymentDialog::save()
{
    PaymentInput in;
    in.supplierId = m_supplier->currentData().toLongLong();
    in.date = m_date->date();
    in.currency = m_currency->currentData().toString();
    in.method = PaymentMethod(m_method->currentData().toInt());
    in.reference = m_reference->text();
    in.note = m_note->text();
    in.autoAllocate = false;
    const Currency currency = m_services.currencies().find(in.currency);
    if (in.supplierId == 0 || !currency.isValid()) {
        ui::setMessage(m_message, tr("Choose the supplier and currency."));
        return;
    }
    if (!readAmount(&in.amount)) {
        ui::setMessage(m_message, tr("Enter the amount paid, such as 1,200."));
        return;
    }
    QString error;
    if (!m_rate->read(&in.rate, &error)) {
        ui::setMessage(m_message, error);
        return;
    }
    for (int row = 0; row < m_deliveries->rowCount(); ++row) {
        const QString text = m_deliveries->item(row, DelPay)->text().trimmed();
        if (text.isEmpty())
            continue;
        AllocationInput a;
        a.receiptId = m_deliveries->item(row, DelNumber)->data(Qt::UserRole).toLongLong();
        if (!parseMoney(text, currency, &a.amount) || a.amount < 0) {
            ui::setMessage(m_message, tr("Enter what is paid against %1 as an amount.")
                                          .arg(m_deliveries->item(row, DelNumber)->text()));
            return;
        }
        if (a.amount > 0)
            in.allocations << a;
    }
    try {
        m_paymentId = m_services.payments().record(in, m_rate->saveRequested());
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

// --- ExpenseDialog ---

ExpenseDialog::ExpenseDialog(Services &services, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_expenseId(0)
{
    ui::prepareDialog(this);
    setWindowTitle(tr("New expense"));
    const QDate today = localToday(services.clock());
    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_date = ui::dateEdit(today);
    m_date->setObjectName(QStringLiteral("date"));
    m_date->setMaximumDate(today);
    form->addRow(tr("&Date:"), m_date);
    m_category = new QComboBox;
    m_category->setObjectName(QStringLiteral("category"));
    for (const ListItem &item : services.lists().items(ListKind::ExpenseCategory))
        m_category->addItem(item.name, item.id);
    form->addRow(tr("&Category:"), m_category);
    m_description = new QLineEdit;
    m_description->setObjectName(QStringLiteral("description"));
    m_description->setMaxLength(200);
    m_description->setPlaceholderText(tr("For example: Electricity for October"));
    form->addRow(tr("D&escription:"), m_description);
    m_amount = new QLineEdit;
    m_amount->setObjectName(QStringLiteral("amount"));
    m_currency = new QComboBox;
    m_currency->setObjectName(QStringLiteral("currency"));
    ui::fillCurrencies(m_currency, services.currencies(), services.currencies().home().code);
    QHBoxLayout *amountRow = new QHBoxLayout;
    amountRow->addWidget(m_amount, 1);
    amountRow->addWidget(m_currency);
    form->addRow(tr("&Amount:"), amountRow);
    m_rate = new RateInput(services);
    form->addRow(QString(), m_rate);
    m_method = new QComboBox;
    m_method->setObjectName(QStringLiteral("method"));
    fillMethods(m_method, PaymentMethod::Cash);
    form->addRow(tr("&Method:"), m_method);
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplier"));
    ui::fillSuppliers(m_supplier, services.suppliers(), 0, tr("None"));
    form->addRow(tr("&Paid to supplier:"), m_supplier);
    m_reference = new QLineEdit;
    m_reference->setObjectName(QStringLiteral("reference"));
    m_reference->setMaxLength(100);
    form->addRow(tr("&Reference:"), m_reference);
    m_note = new QLineEdit;
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setMaxLength(500);
    form->addRow(tr("&Note:"), m_note);
    layout->addLayout(form);
    QLabel *help = ui::plainLabel(tr("Deliveries of stock are paid on the Payables tab, not entered here. The expense "
                                     "categories can be changed in Settings > Lists."));
    help->setWordWrap(true);
    layout->addWidget(help);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("save"));
    connect(buttons, &QDialogButtonBox::accepted, this, &ExpenseDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    connect(m_currency, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &ExpenseDialog::currencyChanged);
    connect(m_date, &QDateEdit::dateChanged, this, &ExpenseDialog::currencyChanged);
    currencyChanged();
    resize(480, sizeHint().height());
}

void ExpenseDialog::currencyChanged()
{
    m_rate->update(m_currency->currentData().toString(), m_date->date());
}

void ExpenseDialog::save()
{
    ExpenseInput in;
    in.date = m_date->date();
    in.categoryId = m_category->currentData().toLongLong();
    in.description = m_description->text();
    in.currency = m_currency->currentData().toString();
    in.method = PaymentMethod(m_method->currentData().toInt());
    in.supplierId = m_supplier->currentData().toLongLong();
    in.reference = m_reference->text();
    in.note = m_note->text();
    const Currency currency = m_services.currencies().find(in.currency);
    if (!currency.isValid() || !parseMoney(m_amount->text(), currency, &in.amount) || in.amount <= 0) {
        ui::setMessage(m_message, tr("Enter the amount, such as 2,500."));
        return;
    }
    QString error;
    if (!m_rate->read(&in.rate, &error)) {
        ui::setMessage(m_message, error);
        return;
    }
    try {
        m_expenseId = m_services.expenses().record(in, m_rate->saveRequested());
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

// --- PayablesTab ---

PayablesTab::PayablesTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("payablesTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *filters = new QHBoxLayout;
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplierFilter"));
    QLabel *supplierLabel = new QLabel(tr("&Supplier:"));
    supplierLabel->setBuddy(m_supplier);
    filters->addWidget(supplierLabel);
    filters->addWidget(m_supplier);
    filters->addStretch(1);
    layout->addLayout(filters);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("payablesTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Delivery") << tr("Supplier") << tr("Invoice")
                                                     << tr("Invoice date") << tr("Due date") << tr("Total")
                                                     << tr("Returns") << tr("Paid") << tr("Still owed") << tr("Status"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 3);
    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *pay = new QPushButton(tr("&Pay supplier..."));
    pay->setObjectName(QStringLiteral("pay"));
    QPushButton *credit = new QPushButton(tr("Use &credit"));
    credit->setObjectName(QStringLiteral("useCredit"));
    credit->setToolTip(tr("Use what the supplier holds as credit against the chosen delivery"));
    buttons->addWidget(pay);
    buttons->addWidget(credit);
    buttons->addStretch(1);
    layout->addLayout(buttons);

    layout->addWidget(ui::plainLabel(tr("Balance by supplier:")));
    m_balances = ui::tableView();
    m_balances->setObjectName(QStringLiteral("balancesTable"));
    m_balanceModel = new QStandardItemModel(this);
    m_balanceModel->setHorizontalHeaderLabels(QStringList() << tr("Supplier") << tr("Currency") << tr("Still owed")
                                                            << tr("Overdue") << tr("Credit held") << tr("Balance"));
    m_balances->setModel(m_balanceModel);
    layout->addWidget(m_balances, 2);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    m_summary->setWordWrap(true);
    layout->addWidget(m_summary);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_supplier, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this, &PayablesTab::refresh);
    connect(pay, &QPushButton::clicked, this, &PayablesTab::pay);
    connect(credit, &QPushButton::clicked, this, &PayablesTab::useCredit);
    refresh();
}

void PayablesTab::refresh()
{
    const qint64 keep = ui::selectedId(m_table);
    const qint64 supplierId = m_supplier->currentData().toLongLong();
    m_model->removeRows(0, m_model->rowCount());
    m_balanceModel->removeRows(0, m_balanceModel->rowCount());
    try {
        ui::fillSuppliers(m_supplier, m_services.suppliers(), supplierId, tr("All suppliers"));
        const QDate today = localToday(m_services.clock());
        int overdue = 0, dueSoon = 0;
        for (const Payable &p : m_services.payments().payables(supplierId)) {
            const Currency currency = m_services.currencies().find(p.currency);
            QList<QStandardItem *> row;
            row << ui::cell(p.number, false, p.receiptId) << ui::cell(p.supplierName) << ui::cell(p.invoiceNumber)
                << ui::cell(toDateText(p.invoiceDate)) << ui::cell(toDateText(p.dueDate))
                << ui::cell(formatMoney(p.total, currency, MoneyLabel::Code), true)
                << ui::cell(p.credited != 0 ? formatAmount(p.credited, currency) : QString(), true)
                << ui::cell(p.paid != 0 ? formatAmount(p.paid, currency) : QString(), true)
                << ui::cell(formatMoney(p.outstanding, currency, MoneyLabel::Code), true)
                << ui::cell(dueText(p, today));
            if (p.daysOverdue(today) > 0) {
                ++overdue;
                for (QStandardItem *item : row)
                    item->setBackground(kOverdue);
            } else if (p.dueDate <= today.addDays(7)) {
                ++dueSoon;
            }
            m_model->appendRow(row);
        }
        for (const SupplierBalance &b : m_services.payments().balances(supplierId)) {
            const Currency currency = m_services.currencies().find(b.currency);
            m_balanceModel->appendRow(QList<QStandardItem *>()
                                      << ui::cell(b.supplierName, false, b.supplierId) << ui::cell(b.currency)
                                      << ui::cell(formatAmount(b.owed, currency), true)
                                      << ui::cell(b.overdue != 0 ? formatAmount(b.overdue, currency) : QString(), true)
                                      << ui::cell(b.credit != 0 ? formatAmount(b.credit, currency) : QString(), true)
                                      << ui::cell(formatMoney(b.balance(), currency, MoneyLabel::Code), true));
        }
        m_summary->setText(m_model->rowCount() == 0
                               ? tr("Nothing is owed.")
                               : tr("%1 deliveries still owed: %2 overdue, %3 more due within 7 days.")
                                     .arg(m_model->rowCount())
                                     .arg(overdue)
                                     .arg(dueSoon));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
    m_balances->resizeColumnsToContents();
    ui::selectId(m_table, keep);
}

void PayablesTab::pay()
{
    qint64 supplierId = m_supplier->currentData().toLongLong();
    const qint64 receiptId = ui::selectedId(m_table);
    try {
        if (receiptId != 0)
            supplierId = m_services.payments().payable(receiptId).supplierId;
    } catch (const Error &) {
    }
    PaymentDialog dialog(m_services, supplierId, this);
    if (dialog.exec() == QDialog::Accepted) {
        ui::setMessage(m_message, tr("%1 recorded.").arg(PaymentService::number(dialog.paymentId())), false);
        refresh();
    }
}

void PayablesTab::useCredit()
{
    const qint64 receiptId = ui::selectedId(m_table);
    if (receiptId == 0) {
        ui::setMessage(m_message, tr("Choose the delivery to use the credit against."));
        return;
    }
    try {
        const Payable p = m_services.payments().payable(receiptId);
        const qint64 used = m_services.payments().applyCredit(receiptId, localToday(m_services.clock()));
        const Currency currency = m_services.currencies().find(p.currency);
        if (used == 0)
            ui::setMessage(m_message, tr("%1 holds no credit in %2.").arg(p.supplierName, p.currency));
        else
            ui::setMessage(m_message, tr("%1 of credit used against %2.")
                                          .arg(formatMoney(used, currency, MoneyLabel::Code), p.number),
                           false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

// --- PaymentsTab ---

PaymentsTab::PaymentsTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("paymentsTab"));
    const QDate today = localToday(services.clock());
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *filters = new QHBoxLayout;
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplierFilter"));
    m_from = ui::dateEdit(firstOfMonth(today));
    m_from->setObjectName(QStringLiteral("from"));
    m_to = ui::dateEdit(today);
    m_to->setObjectName(QStringLiteral("to"));
    m_showVoided = new QCheckBox(tr("Show &voided"));
    m_showVoided->setObjectName(QStringLiteral("showVoided"));
    m_showVoided->setChecked(true);
    filters->addWidget(ui::plainLabel(tr("Supplier:")));
    filters->addWidget(m_supplier);
    filters->addWidget(ui::plainLabel(tr("From:")));
    filters->addWidget(m_from);
    filters->addWidget(ui::plainLabel(tr("To:")));
    filters->addWidget(m_to);
    filters->addWidget(m_showVoided);
    filters->addStretch(1);
    layout->addLayout(filters);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("paymentsTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Payment") << tr("Date") << tr("Supplier") << tr("Amount")
                                                     << tr("Method") << tr("Reference") << tr("Credit left")
                                                     << tr("Status"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    m_details = ui::plainLabel();
    m_details->setObjectName(QStringLiteral("details"));
    m_details->setWordWrap(true);
    layout->addWidget(m_details);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    m_summary->setWordWrap(true);
    layout->addWidget(m_summary);

    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(tr("&New payment..."));
    add->setObjectName(QStringLiteral("newPayment"));
    m_reason = new QLineEdit;
    m_reason->setObjectName(QStringLiteral("voidReason"));
    m_reason->setPlaceholderText(tr("Reason for voiding"));
    m_reason->setMaxLength(500);
    QPushButton *voidButton = new QPushButton(tr("&Void payment"));
    voidButton->setObjectName(QStringLiteral("voidPayment"));
    buttons->addWidget(add);
    buttons->addStretch(1);
    buttons->addWidget(m_reason, 2);
    buttons->addWidget(voidButton);
    layout->addLayout(buttons);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_supplier, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this, &PaymentsTab::refresh);
    connect(m_from, &QDateEdit::dateChanged, this, &PaymentsTab::refresh);
    connect(m_to, &QDateEdit::dateChanged, this, &PaymentsTab::refresh);
    connect(m_showVoided, &QCheckBox::toggled, this, &PaymentsTab::refresh);
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &PaymentsTab::showDetails);
    connect(add, &QPushButton::clicked, this, &PaymentsTab::newPayment);
    connect(voidButton, &QPushButton::clicked, this, &PaymentsTab::voidPayment);
    refresh();
}

void PaymentsTab::refresh()
{
    const qint64 keep = ui::selectedId(m_table);
    const qint64 supplierId = m_supplier->currentData().toLongLong();
    m_model->removeRows(0, m_model->rowCount());
    try {
        ui::fillSuppliers(m_supplier, m_services.suppliers(), supplierId, tr("All suppliers"));
        const Currency home = m_services.currencies().home();
        PaymentFilter filter;
        filter.supplierId = supplierId;
        filter.from = m_from->date();
        filter.to = m_to->date();
        filter.includeVoided = m_showVoided->isChecked();
        qint64 totalHome = 0;
        for (const Payment &p : m_services.payments().list(filter)) {
            const Currency currency = m_services.currencies().find(p.currency);
            QList<QStandardItem *> row;
            row << ui::cell(p.number(), false, p.id) << ui::cell(toDateText(p.date)) << ui::cell(p.supplierName)
                << ui::cell(ui::moneyPair(currency, p.amount, home, p.amountHome), true)
                << ui::cell(paymentMethodName(p.method)) << ui::cell(p.reference)
                << ui::cell(!p.voided && p.unallocated() != 0 ? formatAmount(p.unallocated(), currency) : QString(), true)
                << ui::cell(p.voided ? tr("Voided: %1").arg(p.voidReason) : QString());
            if (p.voided) {
                for (QStandardItem *item : row)
                    item->setBackground(kVoided);
            } else {
                totalHome += p.amountHome;
            }
            m_model->appendRow(row);
        }
        const qint64 difference = m_services.payments().exchangeDifference(m_from->date(), m_to->date());
        QString summary = tr("Paid in the period: %1.").arg(ui::money(home, totalHome));
        if (difference > 0)
            summary += QLatin1Char(' ') + tr("Exchange gain: %1.").arg(ui::money(home, difference));
        else if (difference < 0)
            summary += QLatin1Char(' ') + tr("Exchange loss: %1.").arg(ui::money(home, -difference));
        m_summary->setText(summary);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
    ui::selectId(m_table, keep);
    showDetails();
}

void PaymentsTab::showDetails()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0) {
        m_details->setText(tr("Choose a payment to see what it paid."));
        return;
    }
    try {
        const Payment p = m_services.payments().get(id);
        const Currency currency = m_services.currencies().find(p.currency);
        QStringList parts;
        for (const Allocation &a : p.allocations)
            parts << tr("%1 (invoice %2): %3").arg(a.receiptNumber, a.invoiceNumber, formatAmount(a.amount, currency));
        QString text = parts.isEmpty() ? tr("%1 paid no delivery.").arg(p.number())
                                       : tr("%1 paid %2.").arg(p.number(), parts.join(QStringLiteral("; ")));
        if (!p.voided && p.unallocated() > 0)
            text += QLatin1Char(' ') + tr("%1 is held as credit.").arg(formatMoney(p.unallocated(), currency, MoneyLabel::Code));
        if (!p.note.isEmpty())
            text += QLatin1Char(' ') + tr("Note: %1").arg(p.note);
        m_details->setText(text);
    } catch (const Error &e) {
        m_details->setText(e.message());
    }
}

void PaymentsTab::newPayment()
{
    PaymentDialog dialog(m_services, m_supplier->currentData().toLongLong(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    refresh();
    ui::selectId(m_table, dialog.paymentId());
}

void PaymentsTab::voidPayment()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0) {
        ui::setMessage(m_message, tr("Choose the payment to void."));
        return;
    }
    if (m_reason->text().trimmed().isEmpty()) {
        ui::setMessage(m_message, tr("Give the reason for voiding the payment."));
        m_reason->setFocus();
        return;
    }
    try {
        const Payment p = m_services.payments().get(id);
        if (p.voided) {
            ui::setMessage(m_message, tr("%1 has already been voided.").arg(p.number()));
            return;
        }
        if (!ui::confirm(this, tr("Void %1? What it paid is owed again. It stays on record, marked voided.")
                                   .arg(p.number())))
            return;
        m_services.payments().voidPayment(id, m_reason->text());
        m_reason->clear();
        ui::setMessage(m_message, tr("%1 voided.").arg(p.number()), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

// --- ExpensesTab ---

ExpensesTab::ExpensesTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("expensesTab"));
    const QDate today = localToday(services.clock());
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *filters = new QHBoxLayout;
    m_from = ui::dateEdit(firstOfMonth(today));
    m_from->setObjectName(QStringLiteral("from"));
    m_to = ui::dateEdit(today);
    m_to->setObjectName(QStringLiteral("to"));
    m_category = new QComboBox;
    m_category->setObjectName(QStringLiteral("categoryFilter"));
    m_showVoided = new QCheckBox(tr("Show &voided"));
    m_showVoided->setObjectName(QStringLiteral("showVoided"));
    m_showVoided->setChecked(true);
    filters->addWidget(ui::plainLabel(tr("From:")));
    filters->addWidget(m_from);
    filters->addWidget(ui::plainLabel(tr("To:")));
    filters->addWidget(m_to);
    filters->addWidget(ui::plainLabel(tr("Category:")));
    filters->addWidget(m_category);
    filters->addWidget(m_showVoided);
    filters->addStretch(1);
    layout->addLayout(filters);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("expensesTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Expense") << tr("Date") << tr("Category")
                                                     << tr("Description") << tr("Amount") << tr("Method")
                                                     << tr("Supplier") << tr("Reference") << tr("Status"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    m_summary->setWordWrap(true);
    layout->addWidget(m_summary);

    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(tr("&New expense..."));
    add->setObjectName(QStringLiteral("newExpense"));
    m_reason = new QLineEdit;
    m_reason->setObjectName(QStringLiteral("voidReason"));
    m_reason->setPlaceholderText(tr("Reason for voiding"));
    m_reason->setMaxLength(500);
    QPushButton *voidButton = new QPushButton(tr("&Void expense"));
    voidButton->setObjectName(QStringLiteral("voidExpense"));
    buttons->addWidget(add);
    buttons->addStretch(1);
    buttons->addWidget(m_reason, 2);
    buttons->addWidget(voidButton);
    layout->addLayout(buttons);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_from, &QDateEdit::dateChanged, this, &ExpensesTab::refresh);
    connect(m_to, &QDateEdit::dateChanged, this, &ExpensesTab::refresh);
    connect(m_category, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this, &ExpensesTab::refresh);
    connect(m_showVoided, &QCheckBox::toggled, this, &ExpensesTab::refresh);
    connect(add, &QPushButton::clicked, this, &ExpensesTab::newExpense);
    connect(voidButton, &QPushButton::clicked, this, &ExpensesTab::voidExpense);
    refresh();
}

void ExpensesTab::refresh()
{
    const qint64 keep = ui::selectedId(m_table);
    const qint64 categoryId = m_category->currentData().toLongLong();
    m_model->removeRows(0, m_model->rowCount());
    try {
        {
            const QSignalBlocker blocker(m_category);
            m_category->clear();
            m_category->addItem(tr("All categories"), qint64(0));
            for (const ListItem &item : m_services.lists().items(ListKind::ExpenseCategory, true))
                m_category->addItem(item.name, item.id);
            ui::selectData(m_category, categoryId);
        }
        const Currency home = m_services.currencies().home();
        ExpenseFilter filter;
        filter.from = m_from->date();
        filter.to = m_to->date();
        filter.categoryId = categoryId;
        filter.includeVoided = m_showVoided->isChecked();
        qint64 total = 0;
        QMap<QString, qint64> byCategory;
        for (const Expense &e : m_services.expenses().list(filter)) {
            const Currency currency = m_services.currencies().find(e.currency);
            QList<QStandardItem *> row;
            row << ui::cell(e.number(), false, e.id) << ui::cell(toDateText(e.date)) << ui::cell(e.categoryName)
                << ui::cell(e.description) << ui::cell(ui::moneyPair(currency, e.amount, home, e.amountHome), true)
                << ui::cell(paymentMethodName(e.method)) << ui::cell(e.supplierName) << ui::cell(e.reference)
                << ui::cell(e.voided ? tr("Voided: %1").arg(e.voidReason) : QString());
            if (e.voided) {
                for (QStandardItem *item : row)
                    item->setBackground(kVoided);
            } else {
                total += e.amountHome;
                byCategory[e.categoryName] += e.amountHome;
            }
            m_model->appendRow(row);
        }
        QStringList parts;
        for (auto it = byCategory.constBegin(); it != byCategory.constEnd(); ++it)
            parts << tr("%1 %2").arg(it.key(), ui::money(home, it.value()));
        m_summary->setText(parts.isEmpty() ? tr("No expenses in the period.")
                                           : tr("Total %1: %2.").arg(ui::money(home, total), parts.join(QStringLiteral(", "))));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
    ui::selectId(m_table, keep);
}

void ExpensesTab::newExpense()
{
    ExpenseDialog dialog(m_services, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    refresh();
    ui::selectId(m_table, dialog.expenseId());
}

void ExpensesTab::voidExpense()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0) {
        ui::setMessage(m_message, tr("Choose the expense to void."));
        return;
    }
    if (m_reason->text().trimmed().isEmpty()) {
        ui::setMessage(m_message, tr("Give the reason for voiding the expense."));
        m_reason->setFocus();
        return;
    }
    try {
        const Expense e = m_services.expenses().get(id);
        if (e.voided) {
            ui::setMessage(m_message, tr("%1 has already been voided.").arg(e.number()));
            return;
        }
        if (!ui::confirm(this, tr("Void %1? It stays on record, marked voided, and no longer counts.").arg(e.number())))
            return;
        m_services.expenses().voidExpense(id, m_reason->text());
        m_reason->clear();
        ui::setMessage(m_message, tr("%1 voided.").arg(e.number()), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

// --- StatementTab ---

StatementTab::StatementTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("statementTab"));
    const QDate today = localToday(services.clock());
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *filters = new QHBoxLayout;
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplier"));
    m_from = ui::dateEdit(firstOfMonth(today).addMonths(-2));
    m_from->setObjectName(QStringLiteral("from"));
    m_to = ui::dateEdit(today);
    m_to->setObjectName(QStringLiteral("to"));
    QPushButton *showButton = new QPushButton(tr("S&how"));
    showButton->setObjectName(QStringLiteral("showStatement"));
    filters->addWidget(ui::plainLabel(tr("Supplier:")));
    filters->addWidget(m_supplier, 1);
    filters->addWidget(ui::plainLabel(tr("From:")));
    filters->addWidget(m_from);
    filters->addWidget(ui::plainLabel(tr("To:")));
    filters->addWidget(m_to);
    filters->addWidget(showButton);
    filters->addStretch(1);
    layout->addLayout(filters);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("statementTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Date") << tr("Number") << tr("Details") << tr("Currency")
                                                     << tr("Owed") << tr("Paid or credited") << tr("Balance"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    m_summary->setWordWrap(true);
    layout->addWidget(m_summary);
    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *printButton = new QPushButton(tr("&Print..."));
    printButton->setObjectName(QStringLiteral("print"));
    QPushButton *pdfButton = new QPushButton(tr("Save P&DF..."));
    pdfButton->setObjectName(QStringLiteral("savePdf"));
    QPushButton *csvButton = new QPushButton(tr("Export &CSV..."));
    csvButton->setObjectName(QStringLiteral("saveCsv"));
    buttons->addStretch(1);
    buttons->addWidget(printButton);
    buttons->addWidget(pdfButton);
    buttons->addWidget(csvButton);
    layout->addLayout(buttons);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(showButton, &QPushButton::clicked, this, &StatementTab::showStatement);
    connect(m_supplier, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this, &StatementTab::showStatement);
    connect(printButton, &QPushButton::clicked, this, &StatementTab::print);
    connect(pdfButton, &QPushButton::clicked, this, &StatementTab::savePdf);
    connect(csvButton, &QPushButton::clicked, this, &StatementTab::saveCsv);
    refresh();
}

void StatementTab::refresh()
{
    try {
        ui::fillSuppliers(m_supplier, m_services.suppliers(), m_supplier->currentData().toLongLong());
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    showStatement();
}

void StatementTab::showStatement()
{
    m_model->removeRows(0, m_model->rowCount());
    const qint64 supplierId = m_supplier->currentData().toLongLong();
    if (supplierId == 0) {
        m_summary->setText(tr("Add a supplier first."));
        return;
    }
    if (m_from->date() > m_to->date()) {
        m_summary->setText(tr("The start of the period is after its end."));
        return;
    }
    try {
        const Statement s = m_services.payments().statement(supplierId, m_from->date(), m_to->date());
        QStringList opening, closing;
        for (auto it = s.opening.constBegin(); it != s.opening.constEnd(); ++it)
            opening << formatMoney(it.value(), m_services.currencies().find(it.key()), MoneyLabel::Code);
        for (auto it = s.closing.constBegin(); it != s.closing.constEnd(); ++it)
            closing << formatMoney(it.value(), m_services.currencies().find(it.key()), MoneyLabel::Code);
        for (const StatementLine &line : s.lines) {
            const Currency currency = m_services.currencies().find(line.currency);
            QString details;
            switch (line.kind) {
            case StatementLine::Delivery:
                details = line.reference.isEmpty() ? tr("Delivery") : tr("Delivery, invoice %1").arg(line.reference);
                break;
            case StatementLine::Return:
                details = tr("Return of %1 from %2").arg(line.description, line.reference);
                break;
            case StatementLine::Payment:
                details = line.reference.isEmpty() ? tr("Payment, %1").arg(line.description.toLower())
                                                   : tr("Payment, %1 %2").arg(line.description.toLower(), line.reference);
                break;
            }
            if (line.excluded)
                details += QLatin1Char(' ') + (line.kind == StatementLine::Payment ? tr("(voided)") : tr("(reversed)"));
            QList<QStandardItem *> row;
            row << ui::cell(toDateText(line.date)) << ui::cell(line.number) << ui::cell(details)
                << ui::cell(line.currency) << ui::cell(line.debit != 0 ? formatAmount(line.debit, currency) : QString(), true)
                << ui::cell(line.credit != 0 ? formatAmount(line.credit, currency) : QString(), true)
                << ui::cell(formatAmount(line.balance, currency), true);
            if (line.excluded) {
                for (QStandardItem *item : row)
                    item->setBackground(kVoided);
            }
            m_model->appendRow(row);
        }
        m_summary->setText(tr("Opening balance: %1. Closing balance: %2.")
                               .arg(opening.isEmpty() ? tr("nothing") : opening.join(QStringLiteral(", ")),
                                    closing.isEmpty() ? tr("nothing") : closing.join(QStringLiteral(", "))));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
}

QString StatementTab::fileStem() const
{
    QString name = m_supplier->currentText();
    name.replace(QRegExp(QStringLiteral("[^A-Za-z0-9 _-]")), QString());
    return tr("Statement %1 %2 to %3").arg(name.trimmed(), toDateText(m_from->date()), toDateText(m_to->date()));
}

bool StatementTab::exportPdf(const QString &path, QString *error) const
{
    try {
        const Statement s =
            m_services.payments().statement(m_supplier->currentData().toLongLong(), m_from->date(), m_to->date());
        QTextDocument document;
        document.setHtml(m_services.payments().statementHtml(s));
        QPdfWriter writer(path);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setResolution(300);
        writer.setTitle(fileStem());
        document.print(&writer);
    } catch (const Error &e) {
        *error = e.message();
        return false;
    }
    QFileInfo written(path);
    if (!written.exists() || written.size() == 0) {
        *error = tr("The file couldn't be written.");
        return false;
    }
    return true;
}

bool StatementTab::exportCsv(const QString &path, QString *error) const
{
    try {
        const Statement s =
            m_services.payments().statement(m_supplier->currentData().toLongLong(), m_from->date(), m_to->date());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            *error = file.errorString();
            return false;
        }
        // A byte order mark, so spreadsheet programs read the file as UTF-8.
        file.write("\xEF\xBB\xBF");
        file.write(m_services.payments().statementCsv(s).toUtf8());
        if (!file.flush()) {
            *error = file.errorString();
            return false;
        }
    } catch (const Error &e) {
        *error = e.message();
        return false;
    }
    return true;
}

void StatementTab::print()
{
    try {
        const Statement s =
            m_services.payments().statement(m_supplier->currentData().toLongLong(), m_from->date(), m_to->date());
        QTextDocument document;
        document.setHtml(m_services.payments().statementHtml(s));
        QPrinter printer;
        printer.setDocName(fileStem());
        QPrintDialog dialog(&printer, this);
        if (dialog.exec() != QDialog::Accepted)
            return;
        document.print(&printer);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void StatementTab::savePdf()
{
    if (m_supplier->currentData().toLongLong() == 0)
        return;
    const QString path = QFileDialog::getSaveFileName(this, tr("Save statement"),
                                                      QDir::home().filePath(fileStem() + QStringLiteral(".pdf")),
                                                      tr("PDF files (*.pdf)"));
    if (path.isEmpty())
        return;
    QString error;
    if (exportPdf(path, &error))
        ui::setMessage(m_message, tr("Saved %1.").arg(QDir::toNativeSeparators(path)), false);
    else
        ui::setMessage(m_message, tr("The PDF can't be saved: %1").arg(error));
}

void StatementTab::saveCsv()
{
    if (m_supplier->currentData().toLongLong() == 0)
        return;
    const QString path = QFileDialog::getSaveFileName(this, tr("Export statement"),
                                                      QDir::home().filePath(fileStem() + QStringLiteral(".csv")),
                                                      tr("CSV files (*.csv)"));
    if (path.isEmpty())
        return;
    QString error;
    if (exportCsv(path, &error))
        ui::setMessage(m_message, tr("Saved %1.").arg(QDir::toNativeSeparators(path)), false);
    else
        ui::setMessage(m_message, tr("The CSV file can't be saved: %1").arg(error));
}

// --- FinancePage ---

FinancePage::FinancePage(Services &services, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("financePage"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addWidget(ui::headingLabel(tr("Finance")));
    m_tabs = new QTabWidget;
    m_tabs->setObjectName(QStringLiteral("financeTabs"));
    m_tabs->addTab(new PayablesTab(services), tr("Pa&yables"));
    m_tabs->addTab(new PaymentsTab(services), tr("Pay&ments"));
    m_tabs->addTab(new ExpensesTab(services), tr("E&xpenses"));
    m_tabs->addTab(new StatementTab(services), tr("Supplier s&tatement"));
    layout->addWidget(m_tabs, 1);
    connect(m_tabs, &QTabWidget::currentChanged, this, &FinancePage::refreshCurrent);
}

void FinancePage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refreshCurrent();
}

void FinancePage::refreshCurrent()
{
    if (QWidget *tab = m_tabs->currentWidget())
        QMetaObject::invokeMethod(tab, "refresh");
}

} // namespace rm
