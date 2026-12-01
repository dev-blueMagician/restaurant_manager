#include "ordersui.h"
#include "texts.h"

#include "clock.h"
#include "currencies.h"
#include "decimal.h"
#include "error.h"
#include "orders.h"
#include "pickers.h"
#include "receiptsui.h"
#include "services.h"
#include "suppliers.h"
#include "uihelpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPageSize>
#include <QPdfWriter>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QTableView>
#include <QTableWidget>
#include <QTextDocument>
#include <QVBoxLayout>

namespace rm {

namespace {

enum OrderColumn { ColItem, ColPacks, ColPrice, ColAmount, ColCount };

QTableWidgetItem *orderCell(const QString &text, bool editable)
{
    QTableWidgetItem *item = new QTableWidgetItem(text);
    if (!editable)
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return item;
}

} // namespace

// --- OrderDialog ---

OrderDialog::OrderDialog(Services &services, qint64 orderId, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_orderId(orderId)
    , m_loading(true)
{
    ui::prepareDialog(this);
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint);
    const QDate today = localToday(services.clock());
    PurchaseOrder order;
    if (orderId != 0)
        order = services.orders().get(orderId);
    setWindowTitle(orderId == 0 ? T("ordersui.new_purchase_order") : T("ordersui.purchase_order").arg(order.number()));

    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplier"));
    form->addRow(T("ordersui.supplier"), m_supplier);
    m_orderDate = ui::dateEdit(order.orderDate.isValid() ? order.orderDate : today);
    m_orderDate->setObjectName(QStringLiteral("orderDate"));
    form->addRow(T("ordersui.order_date"), m_orderDate);
    m_hasExpected = new QCheckBox(T("ordersui.deliver_by"));
    m_hasExpected->setObjectName(QStringLiteral("hasExpected"));
    m_expectedDate = ui::dateEdit(order.expectedDate.isValid() ? order.expectedDate : today.addDays(2));
    m_expectedDate->setObjectName(QStringLiteral("expectedDate"));
    m_hasExpected->setChecked(order.expectedDate.isValid());
    form->addRow(m_hasExpected, m_expectedDate);
    m_currency = new QComboBox;
    m_currency->setObjectName(QStringLiteral("currency"));
    form->addRow(T("ordersui.currency"), m_currency);
    layout->addLayout(form);

    m_lines = new QTableWidget(0, ColCount);
    m_lines->setObjectName(QStringLiteral("linesTable"));
    m_lines->setHorizontalHeaderLabels(QStringList() << T("ordersui.item") << T("ordersui.packs") << T("ordersui.price_per_pack")
                                                     << T("ordersui.amount"));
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
    m_newPacks->setPlaceholderText(T("ordersui.packs"));
    m_newPrice = new QLineEdit;
    m_newPrice->setObjectName(QStringLiteral("newPrice"));
    m_newPrice->setPlaceholderText(T("ordersui.price_per_pack"));
    QPushButton *add = new QPushButton(T("ordersui.add_line"));
    add->setObjectName(QStringLiteral("addLine"));
    QPushButton *remove = new QPushButton(T("ordersui.remove_line"));
    remove->setObjectName(QStringLiteral("removeLine"));
    QLabel *itemLabel = new QLabel(T("ordersui.item_2"));
    itemLabel->setBuddy(m_newItem);
    addRow->addWidget(itemLabel);
    addRow->addWidget(m_newItem, 3);
    addRow->addWidget(m_newPacks, 1);
    addRow->addWidget(m_newPrice, 1);
    addRow->addWidget(add);
    addRow->addWidget(remove);
    layout->addLayout(addRow);

    QFormLayout *bottom = new QFormLayout;
    m_note = new QLineEdit(order.note);
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setMaxLength(1000);
    bottom->addRow(T("ordersui.note_to_supplier"), m_note);
    layout->addLayout(bottom);
    m_total = ui::plainLabel();
    m_total->setObjectName(QStringLiteral("total"));
    layout->addWidget(m_total);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("save"));
    connect(buttons, &QDialogButtonBox::accepted, this, &OrderDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    typedef void (QComboBox::*IndexSignal)(int);
    connect(m_supplier, static_cast<IndexSignal>(&QComboBox::currentIndexChanged), this, &OrderDialog::supplierChanged);
    connect(m_newItem, static_cast<IndexSignal>(&QComboBox::currentIndexChanged), this, &OrderDialog::itemPicked);
    connect(m_currency, static_cast<IndexSignal>(&QComboBox::currentIndexChanged), this, &OrderDialog::updateTotal);
    connect(m_lines, &QTableWidget::itemChanged, this, &OrderDialog::updateTotal);
    connect(add, &QPushButton::clicked, this, &OrderDialog::addLineClicked);
    connect(m_newPrice, &QLineEdit::returnPressed, this, &OrderDialog::addLineClicked);
    connect(remove, &QPushButton::clicked, this, &OrderDialog::removeLine);

    try {
        ui::fillSuppliers(m_supplier, services.suppliers(), order.supplierId);
        const qint64 supplierId = m_supplier->currentData().toLongLong();
        const QString currency = !order.currency.isEmpty()
            ? order.currency
            : (supplierId ? services.suppliers().get(supplierId).currency : services.currencies().home().code);
        ui::fillCurrencies(m_currency, services.currencies(), currency);
        fillItems();
        m_loading = false;
        const Currency c = services.currencies().find(currency);
        for (const OrderLine &line : order.lines)
            addLine(line.itemId, formatScaled(line.packs, kQuantityScale, 0), formatAmount(line.price, c));
    } catch (const Error &e) {
        m_loading = false;
        ui::setMessage(m_message, e.message());
    }
    itemPicked();
    updateTotal();
    resize(760, 560);
}

void OrderDialog::fillItems()
{
    const QSignalBlocker blocker(m_newItem);
    m_newItem->clear();
    const qint64 supplierId = m_supplier->currentData().toLongLong();
    if (supplierId == 0)
        return;
    for (const SupplierItem &item : m_services.suppliers().items(supplierId))
        m_newItem->addItem(item.description(), item.id);
}

void OrderDialog::supplierChanged()
{
    if (m_loading)
        return;
    try {
        m_lines->setRowCount(0);
        fillItems();
        const qint64 supplierId = m_supplier->currentData().toLongLong();
        if (supplierId != 0)
            ui::fillCurrencies(m_currency, m_services.currencies(), m_services.suppliers().get(supplierId).currency);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    itemPicked();
    updateTotal();
}

void OrderDialog::itemPicked()
{
    const qint64 itemId = m_newItem->currentData().toLongLong();
    if (itemId == 0)
        return;
    try {
        const SupplierItem item = m_services.suppliers().item(itemId);
        const QString code = m_currency->currentData().toString();
        m_newPrice->setText(item.hasPrice && item.lastCurrency == code
                                ? formatAmount(item.lastPrice, m_services.currencies().find(code))
                                : QString());
    } catch (const Error &) {
    }
}

void OrderDialog::addLine(qint64 itemId, const QString &packs, const QString &price)
{
    try {
        const SupplierItem item = m_services.suppliers().item(itemId);
        const bool wasLoading = m_loading;
        m_loading = true;
        const int row = m_lines->rowCount();
        m_lines->insertRow(row);
        QTableWidgetItem *name = new QTableWidgetItem(item.description());
        name->setFlags(name->flags() & ~Qt::ItemIsEditable);
        name->setData(Qt::UserRole, itemId);
        m_lines->setItem(row, ColItem, name);
        m_lines->setItem(row, ColPacks, orderCell(packs, true));
        m_lines->setItem(row, ColPrice, orderCell(price, true));
        m_lines->setItem(row, ColAmount, orderCell(QString(), false));
        m_loading = wasLoading;
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_lines->resizeColumnsToContents();
    updateTotal();
}

int OrderDialog::lineCount() const
{
    return m_lines->rowCount();
}

void OrderDialog::addLineClicked()
{
    const qint64 itemId = m_newItem->currentData().toLongLong();
    if (itemId == 0) {
        ui::setMessage(m_message, T("ordersui.this_supplier_has_no_catalogue"));
        return;
    }
    for (int row = 0; row < m_lines->rowCount(); ++row) {
        if (m_lines->item(row, ColItem)->data(Qt::UserRole).toLongLong() == itemId) {
            ui::setMessage(m_message, T("ordersui.that_item_is_already_on"));
            return;
        }
    }
    if (m_newPacks->text().trimmed().isEmpty()) {
        ui::setMessage(m_message, T("ordersui.enter_how_many_packs_to"));
        m_newPacks->setFocus();
        return;
    }
    addLine(itemId, m_newPacks->text(), m_newPrice->text());
    m_newPacks->clear();
    m_newItem->setFocus();
}

void OrderDialog::removeLine()
{
    const int row = m_lines->currentRow();
    if (row >= 0)
        m_lines->removeRow(row);
    updateTotal();
}

void OrderDialog::updateTotal()
{
    if (m_loading)
        return;
    const Currency currency = m_services.currencies().find(m_currency->currentData().toString());
    if (!currency.isValid())
        return;
    m_loading = true;
    qint64 total = 0;
    bool complete = true;
    for (int row = 0; row < m_lines->rowCount(); ++row) {
        qint64 packs = 0, price = 0;
        if (parseScaled(m_lines->item(row, ColPacks)->text(), kQuantityScale, &packs)
            && parseMoney(m_lines->item(row, ColPrice)->text(), currency, &price)) {
            const qint64 amount = mulDiv(packs, price, powerOf10(kQuantityScale));
            m_lines->item(row, ColAmount)->setText(formatAmount(amount, currency));
            total += amount;
        } else {
            m_lines->item(row, ColAmount)->setText(QString());
            complete = false;
        }
    }
    m_loading = false;
    m_total->setText(complete ? T("ordersui.total").arg(formatMoney(total, currency, MoneyLabel::Code))
                              : T("ordersui.some_lines_need_number_of"));
}

void OrderDialog::save()
{
    PurchaseOrder order;
    try {
        if (m_orderId != 0)
            order = m_services.orders().get(m_orderId);
        order.supplierId = m_supplier->currentData().toLongLong();
        order.orderDate = m_orderDate->date();
        order.expectedDate = m_hasExpected->isChecked() ? m_expectedDate->date() : QDate();
        order.currency = m_currency->currentData().toString();
        order.note = m_note->text();
        const Currency currency = m_services.currencies().find(order.currency);
        order.lines.clear();
        for (int row = 0; row < m_lines->rowCount(); ++row) {
            OrderLine line;
            line.itemId = m_lines->item(row, ColItem)->data(Qt::UserRole).toLongLong();
            const QString name = m_lines->item(row, ColItem)->text();
            if (!parseScaled(m_lines->item(row, ColPacks)->text(), kQuantityScale, &line.packs) || line.packs <= 0) {
                ui::setMessage(m_message, T("ordersui.enter_how_many_packs_of").arg(name));
                return;
            }
            const QString priceText = m_lines->item(row, ColPrice)->text();
            if (!priceText.trimmed().isEmpty() && !parseMoney(priceText, currency, &line.price)) {
                ui::setMessage(m_message, T("ordersui.price_of_isn_t_amount").arg(name, currency.code));
                return;
            }
            order.lines << line;
        }
        if (m_orderId == 0)
            m_orderId = m_services.orders().create(order);
        else
            m_services.orders().update(order);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

// --- OrdersTab ---

OrdersTab::OrdersTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("ordersTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *filters = new QHBoxLayout;
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplierFilter"));
    m_showClosed = new QCheckBox(T("ordersui.show_received_and_cancelled"));
    m_showClosed->setObjectName(QStringLiteral("showClosed"));
    filters->addWidget(m_supplier, 2);
    filters->addWidget(m_showClosed);
    filters->addStretch(1);
    layout->addLayout(filters);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("ordersTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("ordersui.number") << T("ordersui.supplier_2") << T("ordersui.ordered")
                                                     << T("ordersui.deliver_by_2") << T("ordersui.status") << T("ordersui.total_2"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);

    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(T("ordersui.new_order"));
    add->setObjectName(QStringLiteral("newOrder"));
    m_edit = new QPushButton(T("ordersui.edit"));
    m_edit->setObjectName(QStringLiteral("editOrder"));
    m_send = new QPushButton(T("ordersui.mark_as_sent"));
    m_send->setObjectName(QStringLiteral("markSent"));
    m_receive = new QPushButton(T("ordersui.receive"));
    m_receive->setObjectName(QStringLiteral("receive"));
    m_cancel = new QPushButton(T("ordersui.cancel_order"));
    m_cancel->setObjectName(QStringLiteral("cancelOrder"));
    m_delete = new QPushButton(T("ordersui.delete_draft"));
    m_delete->setObjectName(QStringLiteral("deleteOrder"));
    m_pdf = new QPushButton(T("ordersui.save_pdf"));
    m_pdf->setObjectName(QStringLiteral("savePdf"));
    m_print = new QPushButton(T("ordersui.print"));
    m_print->setObjectName(QStringLiteral("print"));
    for (QPushButton *b : { add, m_edit, m_send, m_receive, m_cancel, m_delete, m_pdf, m_print })
        buttons->addWidget(b);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_supplier, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &OrdersTab::refresh);
    connect(m_showClosed, &QCheckBox::toggled, this, &OrdersTab::refresh);
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &OrdersTab::updateButtons);
    connect(m_table, &QTableView::activated, this, &OrdersTab::editOrder);
    connect(add, &QPushButton::clicked, this, &OrdersTab::newOrder);
    connect(m_edit, &QPushButton::clicked, this, &OrdersTab::editOrder);
    connect(m_send, &QPushButton::clicked, this, &OrdersTab::markSent);
    connect(m_receive, &QPushButton::clicked, this, &OrdersTab::receive);
    connect(m_cancel, &QPushButton::clicked, this, &OrdersTab::cancelOrder);
    connect(m_delete, &QPushButton::clicked, this, &OrdersTab::deleteDraft);
    connect(m_pdf, &QPushButton::clicked, this, &OrdersTab::savePdf);
    connect(m_print, &QPushButton::clicked, this, &OrdersTab::print);
    refresh();
}

void OrdersTab::refresh()
{
    const qint64 keep = ui::selectedId(m_table);
    m_model->removeRows(0, m_model->rowCount());
    try {
        ui::fillSuppliers(m_supplier, m_services.suppliers(), m_supplier->currentData().toLongLong(),
                          T("ordersui.all_suppliers"));
        for (const PurchaseOrder &o : m_services.orders().list(m_supplier->currentData().toLongLong())) {
            const bool closed = o.status == OrderStatus::Received || o.status == OrderStatus::Cancelled;
            if (closed && !m_showClosed->isChecked())
                continue;
            const Currency currency = m_services.currencies().find(o.currency);
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(o.number(), false, o.id) << ui::cell(o.supplierName)
                               << ui::cell(toDateText(o.orderDate))
                               << ui::cell(o.expectedDate.isValid() ? toDateText(o.expectedDate) : QString())
                               << ui::cell(OrderService::statusText(o.status))
                               << ui::cell(formatMoney(o.total(), currency, MoneyLabel::Code), true));
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
    ui::selectId(m_table, keep);
    updateButtons();
}

void OrdersTab::updateButtons()
{
    const qint64 id = ui::selectedId(m_table);
    OrderStatus status = OrderStatus::Cancelled;
    if (id != 0) {
        try {
            status = m_services.orders().get(id).status;
        } catch (const Error &) {
        }
    }
    const bool draft = id != 0 && status == OrderStatus::Draft;
    const bool open = id != 0 && (status == OrderStatus::Sent || status == OrderStatus::PartlyReceived);
    m_edit->setEnabled(draft);
    m_send->setEnabled(draft);
    m_receive->setEnabled(open);
    m_cancel->setEnabled(draft || open);
    m_delete->setEnabled(draft);
    m_pdf->setEnabled(id != 0);
    m_print->setEnabled(id != 0);
}

void OrdersTab::newOrder()
{
    OrderDialog dialog(m_services, 0, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    refresh();
    ui::selectId(m_table, dialog.orderId());
}

void OrdersTab::editOrder()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        if (m_services.orders().get(id).status != OrderStatus::Draft) {
            ui::setMessage(m_message, T("ordersui.only_draft_can_be_changed"));
            return;
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    OrderDialog dialog(m_services, id, this);
    if (dialog.exec() == QDialog::Accepted)
        refresh();
}

void OrdersTab::markSent()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        m_services.orders().markSent(id);
        ui::setMessage(m_message, T("ordersui.marked_as_sent_its_lines").arg(OrderService::number(id)),
                       false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

void OrdersTab::receive()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    ReceiptDialog dialog(m_services, id, this);
    if (dialog.exec() == QDialog::Accepted)
        ui::setMessage(m_message, T("ordersui.posted").arg(ReceiptService::number(dialog.receiptId())), false);
    refresh();
}

void OrdersTab::cancelOrder()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    if (!ui::confirm(this, T("ordersui.cancel_anything_not_yet_delivered")
                               .arg(OrderService::number(id))))
        return;
    try {
        m_services.orders().cancel(id);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

void OrdersTab::deleteDraft()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    if (!ui::confirm(this, T("ordersui.delete_draft_2").arg(OrderService::number(id))))
        return;
    try {
        m_services.orders().removeDraft(id);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

bool OrdersTab::exportPdf(qint64 orderId, const QString &path, QString *error) const
{
    try {
        QTextDocument document;
        document.setHtml(m_services.orders().html(orderId));
        QPdfWriter writer(path);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setResolution(300);
        writer.setTitle(OrderService::number(orderId));
        document.print(&writer); // lays the document out on the writer's pages itself
    } catch (const Error &e) {
        *error = e.message();
        return false;
    }
    QFileInfo written(path);
    if (!written.exists() || written.size() == 0) {
        *error = T("ordersui.file_couldn_t_be_written");
        return false;
    }
    return true;
}

void OrdersTab::savePdf()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    const QString path = QFileDialog::getSaveFileName(
        this, T("ordersui.save_purchase_order"), QDir::home().filePath(OrderService::number(id) + QStringLiteral(".pdf")),
        T("ordersui.pdf_files_pdf"));
    if (path.isEmpty())
        return;
    QString error;
    if (exportPdf(id, path, &error))
        ui::setMessage(m_message, T("ordersui.saved").arg(QDir::toNativeSeparators(path)), false);
    else
        ui::setMessage(m_message, T("ordersui.pdf_can_t_be_saved").arg(error));
}

void OrdersTab::print()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        QTextDocument document;
        document.setHtml(m_services.orders().html(id));
        QPrinter printer;
        printer.setDocName(OrderService::number(id));
        QPrintDialog dialog(&printer, this);
        if (dialog.exec() != QDialog::Accepted)
            return;
        document.print(&printer);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

} // namespace rm
