#include "receiptsui.h"
#include "texts.h"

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
#include "theme.h"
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
    setWindowTitle(T("receiptsui.new_delivery"));
    const QDate today = localToday(services.clock());

    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *top = new QHBoxLayout;
    QFormLayout *left = new QFormLayout;
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplier"));
    left->addRow(T("receiptsui.supplier"), m_supplier);
    m_order = new QComboBox;
    m_order->setObjectName(QStringLiteral("order"));
    left->addRow(T("receiptsui.against_order"), m_order);
    m_date = ui::dateEdit(today);
    m_date->setObjectName(QStringLiteral("date"));
    m_date->setMaximumDate(today);
    left->addRow(T("receiptsui.arrived_on"), m_date);
    top->addLayout(left, 1);
    QFormLayout *right = new QFormLayout;
    m_invoiceNumber = new QLineEdit;
    m_invoiceNumber->setObjectName(QStringLiteral("invoiceNumber"));
    m_invoiceNumber->setMaxLength(60);
    right->addRow(T("receiptsui.invoice_number"), m_invoiceNumber);
    m_invoiceDate = ui::dateEdit(today);
    m_invoiceDate->setObjectName(QStringLiteral("invoiceDate"));
    right->addRow(T("receiptsui.invoice_date"), m_invoiceDate);
    m_currency = new QComboBox;
    m_currency->setObjectName(QStringLiteral("currency"));
    m_rate = new QLineEdit;
    m_rate->setObjectName(QStringLiteral("rate"));
    QHBoxLayout *currencyRow = new QHBoxLayout;
    currencyRow->addWidget(m_currency, 1);
    QLabel *rateLabel = new QLabel(T("receiptsui.rate"));
    rateLabel->setBuddy(m_rate);
    currencyRow->addWidget(rateLabel);
    currencyRow->addWidget(m_rate, 1);
    right->addRow(T("receiptsui.currency"), currencyRow);
    m_rateInfo = ui::plainLabel();
    m_rateInfo->setObjectName(QStringLiteral("rateInfo"));
    m_rateInfo->setWordWrap(true);
    right->addRow(QString(), m_rateInfo);
    m_saveRate = new QCheckBox(T("receiptsui.save_this_rate_to_rate"));
    m_saveRate->setObjectName(QStringLiteral("saveRate"));
    right->addRow(QString(), m_saveRate);
    top->addLayout(right, 1);
    layout->addLayout(top);

    m_lines = new QTableWidget(0, ColCount);
    m_lines->setObjectName(QStringLiteral("linesTable"));
    m_lines->setHorizontalHeaderLabels(QStringList() << T("receiptsui.item") << T("receiptsui.packs") << T("receiptsui.price_per_pack") << T("receiptsui.amount")
                                                     << T("receiptsui.cost_home_currency") << T("receiptsui.price_change"));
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
    m_newPacks->setPlaceholderText(T("receiptsui.packs"));
    m_newPrice = new QLineEdit;
    m_newPrice->setObjectName(QStringLiteral("newPrice"));
    m_newPrice->setPlaceholderText(T("receiptsui.price_per_pack"));
    QPushButton *add = new QPushButton(T("receiptsui.add_line"));
    add->setObjectName(QStringLiteral("addLine"));
    QPushButton *remove = new QPushButton(T("receiptsui.remove_line"));
    remove->setObjectName(QStringLiteral("removeLine"));
    QLabel *itemLabel = new QLabel(T("receiptsui.item_2"));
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
    bottom->addRow(T("receiptsui.discount"), m_discount);
    m_charges = new QLineEdit;
    m_charges->setObjectName(QStringLiteral("charges"));
    bottom->addRow(T("receiptsui.delivery_and_other_charges"), m_charges);
    m_note = new QLineEdit;
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setMaxLength(500);
    bottom->addRow(T("receiptsui.note"), m_note);
    layout->addLayout(bottom);

    m_totals = ui::plainLabel();
    m_totals->setObjectName(QStringLiteral("totals"));
    m_totals->setWordWrap(true);
    m_totals->setFont(ui::themeFont(ui::FontStyle::Heading, ui::FontSize::Normal));
    layout->addWidget(m_totals);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    m_post = buttons->addButton(T("receiptsui.post_delivery"), QDialogButtonBox::AcceptRole);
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
    m_order->addItem(T("receiptsui.none_direct_purchase"), qint64(0));
    const qint64 supplierId = m_supplier->currentData().toLongLong();
    if (supplierId == 0)
        return;
    for (const PurchaseOrder &o : m_services.orders().list(supplierId, true))
        m_order->addItem(T("receiptsui.ordered").arg(o.number(), toDateText(o.orderDate)), o.id);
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
            ui::setMessage(m_message, T("receiptsui.add_supplier_and_its_catalogue"));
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
                m_rateInfo->setText(T("receiptsui.1_from_rate_list_for")
                                        .arg(m_services.currencies().find(code).name, formatRate(found.rate), home.name,
                                             toDateText(found.date)));
                m_saveRate->setChecked(false);
            } else {
                m_rate->clear();
                m_rateInfo->setText(T("receiptsui.there_is_no_rate_on")
                                        .arg(m_services.currencies().find(code).name, toDateText(m_date->date()),
                                             home.name));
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
        ui::setMessage(m_message, T("receiptsui.this_supplier_has_no_catalogue"));
        return;
    }
    if (m_newPacks->text().trimmed().isEmpty()) {
        ui::setMessage(m_message, T("receiptsui.enter_how_many_packs_arrived"));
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
        *error = T("receiptsui.choose_supplier_and_currency");
        return false;
    }
    if (currency.code == home.code) {
        in->rate = kRateOne;
    } else if (!parseRate(m_rate->text(), &in->rate)) {
        *error = T("receiptsui.enter_exchange_rate_how_many").arg(home.name, currency.name);
        return false;
    }
    in->discount = 0;
    in->charges = 0;
    if (!m_discount->text().trimmed().isEmpty() && !parseMoney(m_discount->text(), currency, &in->discount)) {
        *error = T("receiptsui.discount_isn_t_amount_in").arg(currency.name);
        return false;
    }
    if (!m_charges->text().trimmed().isEmpty() && !parseMoney(m_charges->text(), currency, &in->charges)) {
        *error = T("receiptsui.charges_aren_t_amount_in").arg(currency.name);
        return false;
    }
    in->lines.clear();
    for (int row = 0; row < m_lines->rowCount(); ++row) {
        ReceiptLineInput line;
        line.itemId = m_lines->item(row, ColItem)->data(Qt::UserRole).toLongLong();
        line.orderLineId = m_lines->item(row, ColItem)->data(Qt::UserRole + 1).toLongLong();
        const QString name = m_lines->item(row, ColItem)->text();
        if (!parseScaled(m_lines->item(row, ColPacks)->text(), kQuantityScale, &line.packs) || line.packs <= 0) {
            *error = T("receiptsui.enter_how_many_packs_of").arg(name);
            return false;
        }
        if (!parseMoney(m_lines->item(row, ColPrice)->text(), currency, &line.price)) {
            *error = T("receiptsui.enter_price_per_pack_of").arg(name, currency.name);
            return false;
        }
        in->lines << line;
    }
    if (in->lines.isEmpty()) {
        *error = T("receiptsui.add_items_that_arrived");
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
            m_lines->item(row, ColCost)->setText(m_services.currencies().both(lc.costHome));
            m_lines->item(row, ColChange)->setText(lc.hasPriceChange ? ui::percentText(lc.priceChange) : QString());
            for (int column = 0; column < ColCount; ++column)
                m_lines->item(row, column)->setBackground(lc.alert ? QBrush(kAlertColour) : QBrush());
        }
        m_loading = false;
        int alerts = 0;
        for (const ReceiptLineCalc &lc : calc.lines)
            alerts += lc.alert ? 1 : 0;
        QString totals = T("receiptsui.lines_total_due")
                             .arg(formatAmount(calc.subtotal, currency),
                                  ui::moneyPair(currency, calc.total, home, calc.totalHome), toDateText(calc.dueDate));
        if (alerts > 0)
            totals += QLatin1Char(' ') + T("receiptsui.price_changes_are_above_alert").arg(alerts);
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
        QString question = T("receiptsui.post_this_delivery_from_it")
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
    m_model->setHorizontalHeaderLabels(QStringList() << T("receiptsui.item") << T("receiptsui.packs") << T("receiptsui.quantity") << T("receiptsui.price_per_pack")
                                                     << T("receiptsui.amount") << T("receiptsui.discount_2") << T("receiptsui.charges") << T("receiptsui.line_total")
                                                     << T("receiptsui.home_cost") << T("receiptsui.price_change") << T("receiptsui.returned"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    m_totals = ui::plainLabel();
    m_totals->setObjectName(QStringLiteral("totals"));
    m_totals->setWordWrap(true);
    layout->addWidget(m_totals);

    QGroupBox *reverseBox = new QGroupBox(T("receiptsui.reverse"));
    QHBoxLayout *reverseRow = new QHBoxLayout(reverseBox);
    m_reason = new QLineEdit;
    m_reason->setObjectName(QStringLiteral("reason"));
    m_reason->setPlaceholderText(T("receiptsui.why_it_is_being_reversed"));
    m_reason->setMaxLength(500);
    m_reverse = new QPushButton(T("receiptsui.reverse_delivery"));
    m_reverse->setObjectName(QStringLiteral("reverse"));
    m_why = ui::plainLabel();
    m_why->setObjectName(QStringLiteral("why"));
    m_why->setWordWrap(true);
    QLabel *reasonLabel = new QLabel(T("receiptsui.reason"));
    reasonLabel->setBuddy(m_reason);
    reverseRow->addWidget(reasonLabel);
    reverseRow->addWidget(m_reason, 1);
    reverseRow->addWidget(m_reverse);
    layout->addWidget(reverseBox);
    layout->addWidget(m_why);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    m_returnGoods = buttons->addButton(T("receiptsui.return_goods"), QDialogButtonBox::ActionRole);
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
        setWindowTitle(T("receiptsui.delivery").arg(r.number()));
        QString header = T("receiptsui.from_arrived_invoice_of_due")
                             .arg(r.number(), r.supplierName, toDateText(r.date),
                                  r.invoiceNumber.isEmpty() ? T("receiptsui.no_number") : r.invoiceNumber,
                                  toDateText(r.invoiceDate), toDateText(r.dueDate));
        if (r.orderId != 0)
            header += QLatin1Char(' ') + T("receiptsui.against").arg(OrderService::number(r.orderId));
        if (currency.code != home.code)
            header += QLatin1Char(' ') + m_services.currencies().describeRate(currency.code, r.rate) + QLatin1Char('.');
        if (r.reversed)
            header += QStringLiteral("\n") + T("receiptsui.reversed_on").arg(toDateText(r.reversedAt.toLocalTime().date()),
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
                               << ui::cell(formatAmount(l.net, currency), true) << ui::cell(m_services.currencies().both(l.costHome), true)
                               << ui::cell(l.hasPriceChange ? ui::percentText(l.priceChange) : QString(), true)
                               << ui::cell(l.returned > 0 ? formatQuantity(l.returned, l.unit) : QString(), true));
        }
        QString totals = T("receiptsui.lines_discount_charges_total")
                             .arg(formatAmount(r.subtotal, currency), formatAmount(r.discount, currency),
                                  formatAmount(r.charges, currency),
                                  ui::moneyPair(currency, r.total, home, r.totalHome));
        if (r.credited > 0)
            totals += QLatin1Char(' ') + T("receiptsui.returns_credited").arg(formatMoney(r.credited, currency));
        m_totals->setText(totals);

        QString why;
        const bool can = m_services.receipts().canReverse(m_receiptId, &why);
        m_reason->setEnabled(can);
        m_reverse->setEnabled(can);
        m_why->setText(can ? T("receiptsui.reversing_keeps_this_delivery_on")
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
        ui::setMessage(m_message, T("receiptsui.give_reason_for_reversal"));
        m_reason->setFocus();
        return;
    }
    try {
        const Receipt r = m_services.receipts().get(m_receiptId);
        if (!ui::confirm(this, T("receiptsui.reverse_its_stock_is_taken")
                                   .arg(r.number())))
            return;
        m_services.receipts().reverse(m_receiptId, m_reason->text());
        ui::setMessage(m_message, T("receiptsui.reversed").arg(r.number()), false);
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
    QLabel *fromLabel = new QLabel(T("receiptsui.from"));
    fromLabel->setBuddy(m_from);
    QLabel *toLabel = new QLabel(T("receiptsui.to"));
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
    m_model->setHorizontalHeaderLabels(QStringList() << T("receiptsui.number") << T("receiptsui.arrived") << T("receiptsui.supplier_2") << T("receiptsui.invoice")
                                                     << T("receiptsui.total") << T("receiptsui.due") << T("receiptsui.status"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    layout->addWidget(m_summary);

    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(T("receiptsui.new_delivery_2"));
    add->setObjectName(QStringLiteral("newReceipt"));
    QPushButton *open = new QPushButton(T("receiptsui.open"));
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
                          T("receiptsui.all_suppliers"));
        const Currency home = m_services.currencies().home();
        ReceiptFilter filter;
        filter.supplierId = m_supplier->currentData().toLongLong();
        filter.from = m_from->date();
        filter.to = m_to->date();
        qint64 totalHome = 0;
        const QList<Receipt> list = m_services.receipts().list(filter);
        for (const Receipt &r : list) {
            const Currency currency = m_services.currencies().find(r.currency);
            QString status = r.reversed ? T("receiptsui.reversed_2") : T("receiptsui.posted");
            if (!r.reversed && r.credited > 0)
                status = T("receiptsui.posted_credited").arg(formatMoney(r.credited, currency));
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(r.number(), false, r.id) << ui::cell(toDateText(r.date))
                               << ui::cell(r.supplierName) << ui::cell(r.invoiceNumber)
                               << ui::cell(ui::moneyPair(currency, r.total, home, r.totalHome), true)
                               << ui::cell(toDateText(r.dueDate)) << ui::cell(status));
            if (!r.reversed)
                totalHome += r.totalHome;
        }
        m_summary->setText(T("receiptsui.deliveries_in_home_currency_not")
                               .arg(list.size())
                               .arg(m_services.currencies().both(totalHome)));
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
    ui::setMessage(m_message, T("receiptsui.posted_2").arg(ReceiptService::number(dialog.receiptId())), false);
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
