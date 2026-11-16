#include "receiptsui.h"

#include "clock.h"
#include "currencies.h"
#include "decimal.h"
#include "error.h"
#include "orders.h"
#include "pickers.h"
#include "receipts.h"
#include "returnsui.h"
#include "services.h"
#include "suppliers.h"
#include "uihelpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QTableView>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rm {

namespace {

enum LineColumn { ColItem, ColPacks, ColPrice, ColAmount, ColCost, ColChange, ColCount };

QTableWidgetItem *fixedCell(const QString &text, bool number = true)
{
    QTableWidgetItem *item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    if (number)
        item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return item;
}

QTableWidgetItem *editableCell(const QString &text)
{
    QTableWidgetItem *item = new QTableWidgetItem(text);
    item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return item;
}

const QColor kAlertColour(255, 224, 178);

} // namespace

// --- ReceiptDialog ---

ReceiptDialog::ReceiptDialog(Services &services, qint64 orderId, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_receiptId(0)
    , m_loading(true)
{
    ui::prepareDialog(this);
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint);
    setWindowTitle(tr("New delivery"));
    const QDate today = localToday(services.clock());

    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *top = new QHBoxLayout;
    QFormLayout *left = new QFormLayout;
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplier"));
    left->addRow(tr("&Supplier:"), m_supplier);
    m_order = new QComboBox;
    m_order->setObjectName(QStringLiteral("order"));
    left->addRow(tr("Against &order:"), m_order);
    m_date = ui::dateEdit(today);
    m_date->setObjectName(QStringLiteral("date"));
    m_date->setMaximumDate(today);
    left->addRow(tr("&Arrived on:"), m_date);
    top->addLayout(left, 1);
    QFormLayout *right = new QFormLayout;
    m_invoiceNumber = new QLineEdit;
    m_invoiceNumber->setObjectName(QStringLiteral("invoiceNumber"));
    m_invoiceNumber->setMaxLength(60);
    right->addRow(tr("&Invoice number:"), m_invoiceNumber);
    m_invoiceDate = ui::dateEdit(today);
    m_invoiceDate->setObjectName(QStringLiteral("invoiceDate"));
    right->addRow(tr("Invoice &date:"), m_invoiceDate);
    m_currency = new QComboBox;
    m_currency->setObjectName(QStringLiteral("currency"));
    m_rate = new QLineEdit;
    m_rate->setObjectName(QStringLiteral("rate"));
    QHBoxLayout *currencyRow = new QHBoxLayout;
    currencyRow->addWidget(m_currency, 1);
    QLabel *rateLabel = new QLabel(tr("&Rate:"));
    rateLabel->setBuddy(m_rate);
    currencyRow->addWidget(rateLabel);
    currencyRow->addWidget(m_rate, 1);
    right->addRow(tr("C&urrency:"), currencyRow);
    m_rateInfo = ui::plainLabel();
    m_rateInfo->setObjectName(QStringLiteral("rateInfo"));
    m_rateInfo->setWordWrap(true);
    right->addRow(QString(), m_rateInfo);
    m_saveRate = new QCheckBox(tr("Save this rate to the rate list"));
    m_saveRate->setObjectName(QStringLiteral("saveRate"));
    right->addRow(QString(), m_saveRate);
    top->addLayout(right, 1);
    layout->addLayout(top);

    m_lines = new QTableWidget(0, ColCount);
    m_lines->setObjectName(QStringLiteral("linesTable"));
    m_lines->setHorizontalHeaderLabels(QStringList() << tr("Item") << tr("Packs") << tr("Price per pack") << tr("Amount")
                                                     << tr("Cost, home currency") << tr("Price change"));
    m_lines->verticalHeader()->setVisible(false);
    m_lines->horizontalHeader()->setStretchLastSection(true);
    m_lines->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_lines->setSelectionMode(QAbstractItemView::SingleSelection);
    m_lines->setTabKeyNavigation(false);
    layout->addWidget(m_lines, 1);

    QHBoxLayout *addRow = new QHBoxLayout;
    m_newItem = new QComboBox;
    m_newItem->setObjectName(QStringLiteral("newItem"));
    m_newPacks = new QLineEdit;
    m_newPacks->setObjectName(QStringLiteral("newPacks"));
    m_newPacks->setPlaceholderText(tr("Packs"));
    m_newPrice = new QLineEdit;
    m_newPrice->setObjectName(QStringLiteral("newPrice"));
    m_newPrice->setPlaceholderText(tr("Price per pack"));
    QPushButton *add = new QPushButton(tr("Add &line"));
    add->setObjectName(QStringLiteral("addLine"));
    QPushButton *remove = new QPushButton(tr("Re&move line"));
    remove->setObjectName(QStringLiteral("removeLine"));
    QLabel *itemLabel = new QLabel(tr("I&tem:"));
    itemLabel->setBuddy(m_newItem);
    addRow->addWidget(itemLabel);
    addRow->addWidget(m_newItem, 3);
    addRow->addWidget(m_newPacks, 1);
    addRow->addWidget(m_newPrice, 1);
    addRow->addWidget(add);
    addRow->addWidget(remove);
    layout->addLayout(addRow);

    QFormLayout *bottom = new QFormLayout;
    m_discount = new QLineEdit;
    m_discount->setObjectName(QStringLiteral("discount"));
    bottom->addRow(tr("Dis&count:"), m_discount);
    m_charges = new QLineEdit;
    m_charges->setObjectName(QStringLiteral("charges"));
    bottom->addRow(tr("Delivery and other c&harges:"), m_charges);
    m_note = new QLineEdit;
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setMaxLength(500);
    bottom->addRow(tr("N&ote:"), m_note);
    layout->addLayout(bottom);

    m_totals = ui::plainLabel();
    m_totals->setObjectName(QStringLiteral("totals"));
    m_totals->setWordWrap(true);
    QFont bold = m_totals->font();
    bold.setBold(true);
    m_totals->setFont(bold);
    layout->addWidget(m_totals);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    m_post = buttons->addButton(tr("&Post delivery..."), QDialogButtonBox::AcceptRole);
    m_post->setObjectName(QStringLiteral("post"));
    buttons->addButton(QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &ReceiptDialog::post);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    typedef void (QComboBox::*IndexSignal)(int);
    connect(m_supplier, static_cast<IndexSignal>(&QComboBox::currentIndexChanged), this, &ReceiptDialog::supplierChanged);
    connect(m_order, static_cast<IndexSignal>(&QComboBox::currentIndexChanged), this, &ReceiptDialog::orderChanged);
    connect(m_currency, static_cast<IndexSignal>(&QComboBox::currentIndexChanged), this,
            &ReceiptDialog::rateSourceChanged);
    connect(m_newItem, static_cast<IndexSignal>(&QComboBox::currentIndexChanged), this, &ReceiptDialog::itemPicked);
    connect(m_date, &QDateEdit::dateChanged, this, &ReceiptDialog::rateSourceChanged);
    connect(m_invoiceDate, &QDateEdit::dateChanged, this, &ReceiptDialog::recalculate);
    connect(m_rate, &QLineEdit::textChanged, this, &ReceiptDialog::recalculate);
    connect(m_discount, &QLineEdit::textChanged, this, &ReceiptDialog::recalculate);
    connect(m_charges, &QLineEdit::textChanged, this, &ReceiptDialog::recalculate);
    connect(m_lines, &QTableWidget::itemChanged, this, &ReceiptDialog::recalculate);
    connect(add, &QPushButton::clicked, this, &ReceiptDialog::addLineClicked);
    connect(m_newPrice, &QLineEdit::returnPressed, this, &ReceiptDialog::addLineClicked);
    connect(remove, &QPushButton::clicked, this, &ReceiptDialog::removeLine);

    try {
        qint64 supplierId = 0;
        if (orderId != 0)
            supplierId = services.orders().get(orderId).supplierId;
        ui::fillSuppliers(m_supplier, services.suppliers(), supplierId);
        ui::fillCurrencies(m_currency, services.currencies(), services.currencies().home().code);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_loading = false;
    supplierChanged();
    if (orderId != 0) {
        ui::selectData(m_order, orderId);
        orderChanged();
    }
    resize(900, 640);
}

void ReceiptDialog::fillOrders(qint64 select)
{
    const QSignalBlocker blocker(m_order);
    m_order->clear();
    m_order->addItem(tr("None: a direct purchase"), qint64(0));
    const qint64 supplierId = m_supplier->currentData().toLongLong();
    if (supplierId == 0)
        return;
    for (const PurchaseOrder &o : m_services.orders().list(supplierId, true))
        m_order->addItem(tr("%1, ordered %2").arg(o.number(), toDateText(o.orderDate)), o.id);
    ui::selectData(m_order, select);
}

void ReceiptDialog::fillItems()
{
    const QSignalBlocker blocker(m_newItem);
    m_newItem->clear();
    const qint64 supplierId = m_supplier->currentData().toLongLong();
    if (supplierId == 0)
        return;
    for (const SupplierItem &item : m_services.suppliers().items(supplierId))
        m_newItem->addItem(item.description(), item.id);
}

void ReceiptDialog::supplierChanged()
{
    if (m_loading)
        return;
    try {
        const qint64 supplierId = m_supplier->currentData().toLongLong();
        m_loading = true;
        m_lines->setRowCount(0);
        fillOrders(0);
        fillItems();
        if (supplierId != 0) {
            const Supplier supplier = m_services.suppliers().get(supplierId);
            ui::fillCurrencies(m_currency, m_services.currencies(), supplier.currency);
        } else {
            ui::setMessage(m_message, tr("Add the supplier and its catalogue on the Suppliers page first."));
        }
        m_loading = false;
        itemPicked();
        rateSourceChanged();
    } catch (const Error &e) {
        m_loading = false;
        ui::setMessage(m_message, e.message());
    }
}

void ReceiptDialog::orderChanged()
{
    if (m_loading)
        return;
    const qint64 orderId = m_order->currentData().toLongLong();
    m_loading = true;
    m_lines->setRowCount(0);
    m_loading = false;
    if (orderId == 0) {
        recalculate();
        return;
    }
    try {
        const PurchaseOrder order = m_services.orders().get(orderId);
        const Currency currency = m_services.currencies().find(order.currency);
        m_loading = true;
        ui::fillCurrencies(m_currency, m_services.currencies(), order.currency);
        m_loading = false;
        rateSourceChanged();
        for (const OrderLine &line : order.lines) {
            if (line.outstanding() > 0)
                addLine(line.itemId, formatScaled(line.outstanding(), kQuantityScale, 0),
                        formatAmount(line.price, currency), line.id);
        }
    } catch (const Error &e) {
        m_loading = false;
        ui::setMessage(m_message, e.message());
    }
}

void ReceiptDialog::rateSourceChanged()
{
    if (m_loading)
        return;
    try {
        const Currency home = m_services.currencies().home();
        const QString code = m_currency->currentData().toString();
        const bool foreign = !code.isEmpty() && code != home.code;
        m_rate->setEnabled(foreign);
        m_saveRate->setVisible(foreign);
        if (!foreign) {
            const QSignalBlocker blocker(m_rate);
            m_rate->setText(QStringLiteral("1"));
            m_rateInfo->clear();
            m_saveRate->setChecked(false);
        } else {
            ExchangeRate found;
            const QSignalBlocker blocker(m_rate);
            if (m_services.currencies().rateOn(code, m_date->date(), &found)) {
                m_rate->setText(formatRate(found.rate));
                m_rateInfo->setText(tr("1 %1 = %2 %3, from the rate list for %4. Change it if your bank charged "
                                       "another rate.")
                                        .arg(code, formatRate(found.rate), home.code, toDateText(found.date)));
                m_saveRate->setChecked(false);
            } else {
                m_rate->clear();
                m_rateInfo->setText(tr("There is no %1 rate on or before %2. Enter how many %3 one %1 is worth.")
                                        .arg(code, toDateText(m_date->date()), home.code));
                m_saveRate->setChecked(true);
            }
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    recalculate();
}

void ReceiptDialog::itemPicked()
{
    const qint64 itemId = m_newItem->currentData().toLongLong();
    if (itemId == 0)
        return;
    try {
        const SupplierItem item = m_services.suppliers().item(itemId);
        const QString code = m_currency->currentData().toString();
        if (item.hasPrice && item.lastCurrency == code)
            m_newPrice->setText(formatAmount(item.lastPrice, m_services.currencies().find(code)));
        else
            m_newPrice->clear();
    } catch (const Error &) {
    }
}

void ReceiptDialog::addLine(qint64 itemId, const QString &packs, const QString &price, qint64 orderLineId)
{
    try {
        const SupplierItem item = m_services.suppliers().item(itemId);
        const bool wasLoading = m_loading;
        m_loading = true;
        const int row = m_lines->rowCount();
        m_lines->insertRow(row);
        QTableWidgetItem *name = fixedCell(item.description(), false);
        name->setData(Qt::UserRole, itemId);
        name->setData(Qt::UserRole + 1, orderLineId);
        m_lines->setItem(row, ColItem, name);
        m_lines->setItem(row, ColPacks, editableCell(packs));
        m_lines->setItem(row, ColPrice, editableCell(price));
        m_lines->setItem(row, ColAmount, fixedCell(QString()));
        m_lines->setItem(row, ColCost, fixedCell(QString()));
        m_lines->setItem(row, ColChange, fixedCell(QString()));
        m_loading = wasLoading;
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_lines->resizeColumnsToContents();
    recalculate();
}

int ReceiptDialog::lineCount() const
{
    return m_lines->rowCount();
}

void ReceiptDialog::addLineClicked()
{
    const qint64 itemId = m_newItem->currentData().toLongLong();
    if (itemId == 0) {
        ui::setMessage(m_message, tr("This supplier has no catalogue items. Add them on the Suppliers page."));
        return;
    }
    if (m_newPacks->text().trimmed().isEmpty()) {
        ui::setMessage(m_message, tr("Enter how many packs arrived."));
        m_newPacks->setFocus();
        return;
    }
    addLine(itemId, m_newPacks->text(), m_newPrice->text());
    m_newPacks->clear();
    itemPicked();
    m_newItem->setFocus();
}

void ReceiptDialog::removeLine()
{
    const int row = m_lines->currentRow();
    if (row < 0)
        return;
    m_lines->removeRow(row);
    recalculate();
}

bool ReceiptDialog::buildInput(ReceiptInput *in, QString *error) const
{
    in->supplierId = m_supplier->currentData().toLongLong();
    in->orderId = m_order->currentData().toLongLong();
    in->date = m_date->date();
    in->invoiceNumber = m_invoiceNumber->text();
    in->invoiceDate = m_invoiceDate->date();
    in->currency = m_currency->currentData().toString();
    in->note = m_note->text();
    const Currency home = m_services.currencies().home();
    const Currency currency = m_services.currencies().find(in->currency);
    if (in->supplierId == 0 || !currency.isValid()) {
        *error = tr("Choose the supplier and currency.");
        return false;
    }
    if (currency.code == home.code) {
        in->rate = kRateOne;
    } else if (!parseRate(m_rate->text(), &in->rate)) {
        *error = tr("Enter the exchange rate: how many %1 one %2 is worth.").arg(home.code, currency.code);
        return false;
    }
    in->discount = 0;
    in->charges = 0;
    if (!m_discount->text().trimmed().isEmpty() && !parseMoney(m_discount->text(), currency, &in->discount)) {
        *error = tr("The discount isn't an amount in %1.").arg(currency.code);
        return false;
    }
    if (!m_charges->text().trimmed().isEmpty() && !parseMoney(m_charges->text(), currency, &in->charges)) {
        *error = tr("The charges aren't an amount in %1.").arg(currency.code);
        return false;
    }
    in->lines.clear();
    for (int row = 0; row < m_lines->rowCount(); ++row) {
        ReceiptLineInput line;
        line.itemId = m_lines->item(row, ColItem)->data(Qt::UserRole).toLongLong();
        line.orderLineId = m_lines->item(row, ColItem)->data(Qt::UserRole + 1).toLongLong();
        const QString name = m_lines->item(row, ColItem)->text();
        if (!parseScaled(m_lines->item(row, ColPacks)->text(), kQuantityScale, &line.packs) || line.packs <= 0) {
            *error = tr("Enter how many packs of %1 arrived, such as 2 or 1.5.").arg(name);
            return false;
        }
        if (!parseMoney(m_lines->item(row, ColPrice)->text(), currency, &line.price)) {
            *error = tr("Enter the price per pack of %1 in %2.").arg(name, currency.code);
            return false;
        }
        in->lines << line;
    }
    if (in->lines.isEmpty()) {
        *error = tr("Add the items that arrived.");
        return false;
    }
    return true;
}

void ReceiptDialog::recalculate()
{
    if (m_loading)
        return;
    ReceiptInput in;
    QString error;
    m_post->setEnabled(false);
    if (!buildInput(&in, &error)) {
        m_totals->clear();
        ui::setMessage(m_message, error, false);
        return;
    }
    try {
        const ReceiptCalc calc = m_services.receipts().calculate(in);
        const Currency home = m_services.currencies().home();
        const Currency currency = m_services.currencies().find(in.currency);
        m_loading = true;
        for (int row = 0; row < m_lines->rowCount() && row < calc.lines.size(); ++row) {
            const ReceiptLineCalc &lc = calc.lines.at(row);
            m_lines->item(row, ColAmount)->setText(formatAmount(lc.amount, currency));
            m_lines->item(row, ColCost)->setText(ui::money(home, lc.costHome));
            m_lines->item(row, ColChange)->setText(lc.hasPriceChange ? ui::percentText(lc.priceChange) : QString());
            for (int column = 0; column < ColCount; ++column)
                m_lines->item(row, column)->setBackground(lc.alert ? QBrush(kAlertColour) : QBrush());
        }
        m_loading = false;
        int alerts = 0;
        for (const ReceiptLineCalc &lc : calc.lines)
            alerts += lc.alert ? 1 : 0;
        QString totals = tr("Lines %1, total %2. Due %3.")
                             .arg(formatAmount(calc.subtotal, currency),
                                  ui::moneyPair(currency, calc.total, home, calc.totalHome), toDateText(calc.dueDate));
        if (alerts > 0)
            totals += QLatin1Char(' ') + tr("%1 price changes are above the alert level (highlighted).").arg(alerts);
        m_totals->setText(totals);
        ui::setMessage(m_message, QString());
        m_post->setEnabled(true);
    } catch (const Error &e) {
        m_loading = false;
        m_totals->clear();
        ui::setMessage(m_message, e.message());
    }
    m_lines->resizeColumnsToContents();
}

void ReceiptDialog::post()
{
    ReceiptInput in;
    QString error;
    if (!buildInput(&in, &error)) {
        ui::setMessage(m_message, error);
        return;
    }
    try {
        const ReceiptCalc calc = m_services.receipts().calculate(in);
        const Currency home = m_services.currencies().home();
        const Currency currency = m_services.currencies().find(in.currency);
        const Supplier supplier = m_services.suppliers().get(in.supplierId);
        QString question = tr("Post this delivery from %1, %2? It adds the stock and records what you owe.")
                               .arg(supplier.name, ui::moneyPair(currency, calc.total, home, calc.totalHome));
        if (!ui::confirm(this, question))
            return;
        m_receiptId = m_services.receipts().post(in, !m_saveRate->isHidden() && m_saveRate->isChecked());
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

// --- ReceiptViewDialog ---

ReceiptViewDialog::ReceiptViewDialog(Services &services, qint64 receiptId, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_receiptId(receiptId)
{
    ui::prepareDialog(this);
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint);
    QVBoxLayout *layout = new QVBoxLayout(this);
    m_header = ui::plainLabel();
    m_header->setObjectName(QStringLiteral("header"));
    m_header->setWordWrap(true);
    layout->addWidget(m_header);
    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("linesTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Item") << tr("Packs") << tr("Quantity") << tr("Price per pack")
                                                     << tr("Amount") << tr("Discount") << tr("Charges") << tr("Line total")
                                                     << tr("Home cost") << tr("Price change") << tr("Returned"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    m_totals = ui::plainLabel();
    m_totals->setObjectName(QStringLiteral("totals"));
    m_totals->setWordWrap(true);
    layout->addWidget(m_totals);

    QGroupBox *reverseBox = new QGroupBox(tr("Reverse"));
    QHBoxLayout *reverseRow = new QHBoxLayout(reverseBox);
    m_reason = new QLineEdit;
    m_reason->setObjectName(QStringLiteral("reason"));
    m_reason->setPlaceholderText(tr("Why it is being reversed"));
    m_reason->setMaxLength(500);
    m_reverse = new QPushButton(tr("&Reverse delivery..."));
    m_reverse->setObjectName(QStringLiteral("reverse"));
    m_why = ui::plainLabel();
    m_why->setObjectName(QStringLiteral("why"));
    m_why->setWordWrap(true);
    QLabel *reasonLabel = new QLabel(tr("Rea&son:"));
    reasonLabel->setBuddy(m_reason);
    reverseRow->addWidget(reasonLabel);
    reverseRow->addWidget(m_reason, 1);
    reverseRow->addWidget(m_reverse);
    layout->addWidget(reverseBox);
    layout->addWidget(m_why);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    m_returnGoods = buttons->addButton(tr("Re&turn goods..."), QDialogButtonBox::ActionRole);
    m_returnGoods->setObjectName(QStringLiteral("returnGoods"));
    buttons->addButton(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    connect(m_reverse, &QPushButton::clicked, this, &ReceiptViewDialog::reverse);
    connect(m_returnGoods, &QPushButton::clicked, this, &ReceiptViewDialog::returnGoods);
    layout->addWidget(buttons);
    load();
    resize(980, 560);
}

void ReceiptViewDialog::load()
{
    m_model->removeRows(0, m_model->rowCount());
    try {
        const Receipt r = m_services.receipts().get(m_receiptId);
        const Currency home = m_services.currencies().home();
        const Currency currency = m_services.currencies().find(r.currency);
        setWindowTitle(tr("Delivery %1").arg(r.number()));
        QString header = tr("%1 from %2. Arrived %3; invoice %4 of %5, due %6.")
                             .arg(r.number(), r.supplierName, toDateText(r.date),
                                  r.invoiceNumber.isEmpty() ? tr("(no number)") : r.invoiceNumber,
                                  toDateText(r.invoiceDate), toDateText(r.dueDate));
        if (r.orderId != 0)
            header += QLatin1Char(' ') + tr("Against %1.").arg(OrderService::number(r.orderId));
        if (currency.code != home.code)
            header += QLatin1Char(' ') + m_services.currencies().describeRate(currency.code, r.rate) + QLatin1Char('.');
        if (r.reversed)
            header += QStringLiteral("\n") + tr("Reversed on %1: %2").arg(toDateText(r.reversedAt.toLocalTime().date()),
                                                                          r.reversalReason);
        if (!r.note.isEmpty())
            header += QStringLiteral("\n") + r.note;
        m_header->setText(header);
        for (const ReceiptLine &l : r.lines) {
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(l.description, false, l.id)
                               << ui::cell(formatScaled(l.packs, kQuantityScale, 0), true)
                               << ui::cell(formatQuantity(l.quantity, l.unit), true)
                               << ui::cell(formatAmount(l.price, currency), true)
                               << ui::cell(formatAmount(l.amount, currency), true)
                               << ui::cell(formatAmount(-l.discountShare, currency), true)
                               << ui::cell(formatAmount(l.chargeShare, currency), true)
                               << ui::cell(formatAmount(l.net, currency), true) << ui::cell(ui::money(home, l.costHome), true)
                               << ui::cell(l.hasPriceChange ? ui::percentText(l.priceChange) : QString(), true)
                               << ui::cell(l.returned > 0 ? formatQuantity(l.returned, l.unit) : QString(), true));
        }
        QString totals = tr("Lines %1, discount %2, charges %3. Total %4.")
                             .arg(formatAmount(r.subtotal, currency), formatAmount(r.discount, currency),
                                  formatAmount(r.charges, currency),
                                  ui::moneyPair(currency, r.total, home, r.totalHome));
        if (r.credited > 0)
            totals += QLatin1Char(' ') + tr("Returns credited: %1.").arg(formatMoney(r.credited, currency, MoneyLabel::Code));
        m_totals->setText(totals);

        QString why;
        const bool can = m_services.receipts().canReverse(m_receiptId, &why);
        m_reason->setEnabled(can);
        m_reverse->setEnabled(can);
        m_why->setText(can ? tr("Reversing keeps this delivery on record and takes its stock back out. Enter the "
                                "corrected delivery afterwards.")
                           : why);
        m_returnGoods->setEnabled(!r.reversed);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
}

void ReceiptViewDialog::reverse()
{
    if (m_reason->text().trimmed().isEmpty()) {
        ui::setMessage(m_message, tr("Give the reason for the reversal."));
        m_reason->setFocus();
        return;
    }
    try {
        const Receipt r = m_services.receipts().get(m_receiptId);
        if (!ui::confirm(this, tr("Reverse %1? Its stock is taken back out and it no longer counts as owed.")
                                   .arg(r.number())))
            return;
        m_services.receipts().reverse(m_receiptId, m_reason->text());
        ui::setMessage(m_message, tr("%1 reversed.").arg(r.number()), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    load();
}

void ReceiptViewDialog::returnGoods()
{
    ReturnDialog dialog(m_services, m_receiptId, this);
    dialog.exec();
    load();
}

// --- ReceiptsTab ---

ReceiptsTab::ReceiptsTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("receiptsTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *filters = new QHBoxLayout;
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplierFilter"));
    const QDate today = localToday(services.clock());
    m_from = ui::dateEdit(today.addDays(-90));
    m_from->setObjectName(QStringLiteral("from"));
    m_to = ui::dateEdit(today);
    m_to->setObjectName(QStringLiteral("to"));
    QLabel *fromLabel = new QLabel(tr("&From:"));
    fromLabel->setBuddy(m_from);
    QLabel *toLabel = new QLabel(tr("&To:"));
    toLabel->setBuddy(m_to);
    filters->addWidget(m_supplier, 2);
    filters->addWidget(fromLabel);
    filters->addWidget(m_from);
    filters->addWidget(toLabel);
    filters->addWidget(m_to);
    filters->addStretch(1);
    layout->addLayout(filters);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("receiptsTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Number") << tr("Arrived") << tr("Supplier") << tr("Invoice")
                                                     << tr("Total") << tr("Due") << tr("Status"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    layout->addWidget(m_summary);

    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(tr("&New delivery..."));
    add->setObjectName(QStringLiteral("newReceipt"));
    QPushButton *open = new QPushButton(tr("&Open..."));
    open->setObjectName(QStringLiteral("openReceipt"));
    buttons->addWidget(add);
    buttons->addWidget(open);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_supplier, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &ReceiptsTab::refresh);
    connect(m_from, &QDateEdit::dateChanged, this, &ReceiptsTab::refresh);
    connect(m_to, &QDateEdit::dateChanged, this, &ReceiptsTab::refresh);
    connect(m_table, &QTableView::activated, this, &ReceiptsTab::openReceipt);
    connect(add, &QPushButton::clicked, this, &ReceiptsTab::newReceipt);
    connect(open, &QPushButton::clicked, this, &ReceiptsTab::openReceipt);
    refresh();
}

void ReceiptsTab::refresh()
{
    const qint64 keep = ui::selectedId(m_table);
    m_model->removeRows(0, m_model->rowCount());
    try {
        ui::fillSuppliers(m_supplier, m_services.suppliers(), m_supplier->currentData().toLongLong(),
                          tr("All suppliers"));
        const Currency home = m_services.currencies().home();
        ReceiptFilter filter;
        filter.supplierId = m_supplier->currentData().toLongLong();
        filter.from = m_from->date();
        filter.to = m_to->date();
        qint64 totalHome = 0;
        const QList<Receipt> list = m_services.receipts().list(filter);
        for (const Receipt &r : list) {
            const Currency currency = m_services.currencies().find(r.currency);
            QString status = r.reversed ? tr("Reversed") : tr("Posted");
            if (!r.reversed && r.credited > 0)
                status = tr("Posted, %1 credited").arg(formatMoney(r.credited, currency, MoneyLabel::Code));
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(r.number(), false, r.id) << ui::cell(toDateText(r.date))
                               << ui::cell(r.supplierName) << ui::cell(r.invoiceNumber)
                               << ui::cell(ui::moneyPair(currency, r.total, home, r.totalHome), true)
                               << ui::cell(toDateText(r.dueDate)) << ui::cell(status));
            if (!r.reversed)
                totalHome += r.totalHome;
        }
        m_summary->setText(tr("%1 deliveries, %2 in the home currency, not counting reversed ones.")
                               .arg(list.size())
                               .arg(ui::money(home, totalHome)));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
    ui::selectId(m_table, keep);
}

void ReceiptsTab::newReceipt()
{
    ReceiptDialog dialog(m_services, 0, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    refresh();
    ui::selectId(m_table, dialog.receiptId());
    ui::setMessage(m_message, tr("%1 posted.").arg(ReceiptService::number(dialog.receiptId())), false);
}

void ReceiptsTab::openReceipt()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    ReceiptViewDialog dialog(m_services, id, this);
    dialog.exec();
    refresh();
}

} // namespace rm
