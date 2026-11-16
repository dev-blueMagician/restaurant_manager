#include "returnsui.h"

#include "clock.h"
#include "currencies.h"
#include "error.h"
#include "pickers.h"
#include "receipts.h"
#include "services.h"
#include "suppliers.h"
#include "uihelpers.h"

#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {

ReturnDialog::ReturnDialog(Services &services, qint64 receiptId, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_returnId(0)
    , m_creditTouched(false)
{
    ui::prepareDialog(this);
    setWindowTitle(tr("Return to supplier"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_supplier = new QComboBox;
    m_supplier->setObjectName(QStringLiteral("supplier"));
    form->addRow(tr("&Supplier:"), m_supplier);
    m_receipt = new QComboBox;
    m_receipt->setObjectName(QStringLiteral("receipt"));
    form->addRow(tr("From &delivery:"), m_receipt);
    m_line = new QComboBox;
    m_line->setObjectName(QStringLiteral("line"));
    form->addRow(tr("&Item:"), m_line);
    m_date = ui::dateEdit(localToday(services.clock()));
    m_date->setObjectName(QStringLiteral("date"));
    m_date->setMaximumDate(localToday(services.clock()));
    form->addRow(tr("Da&te:"), m_date);
    m_quantity = new QLineEdit;
    m_quantity->setObjectName(QStringLiteral("quantity"));
    m_unit = ui::plainLabel();
    QHBoxLayout *quantityRow = new QHBoxLayout;
    quantityRow->addWidget(m_quantity, 1);
    quantityRow->addWidget(m_unit);
    form->addRow(tr("&Quantity returned:"), quantityRow);
    m_credit = new QLineEdit;
    m_credit->setObjectName(QStringLiteral("credit"));
    m_creditCurrency = ui::plainLabel();
    QHBoxLayout *creditRow = new QHBoxLayout;
    creditRow->addWidget(m_credit, 1);
    creditRow->addWidget(m_creditCurrency);
    form->addRow(tr("&Credit:"), creditRow);
    m_reason = new QLineEdit;
    m_reason->setObjectName(QStringLiteral("reason"));
    m_reason->setMaxLength(500);
    form->addRow(tr("&Reason:"), m_reason);
    layout->addLayout(form);
    m_info = ui::plainLabel();
    m_info->setObjectName(QStringLiteral("info"));
    m_info->setWordWrap(true);
    layout->addWidget(m_info);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    QPushButton *post = buttons->addButton(tr("&Post return..."), QDialogButtonBox::AcceptRole);
    post->setObjectName(QStringLiteral("post"));
    buttons->addButton(QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &ReturnDialog::post);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    typedef void (QComboBox::*IndexSignal)(int);
    connect(m_supplier, static_cast<IndexSignal>(&QComboBox::currentIndexChanged), this, &ReturnDialog::supplierChanged);
    connect(m_receipt, static_cast<IndexSignal>(&QComboBox::currentIndexChanged), this, &ReturnDialog::receiptChanged);
    connect(m_line, static_cast<IndexSignal>(&QComboBox::currentIndexChanged), this, &ReturnDialog::lineChanged);
    connect(m_quantity, &QLineEdit::textChanged, this, &ReturnDialog::quantityChanged);
    connect(m_credit, &QLineEdit::textEdited, this, [this]() { m_creditTouched = true; });

    try {
        qint64 supplierId = 0;
        if (receiptId != 0)
            supplierId = services.receipts().get(receiptId).supplierId;
        ui::fillSuppliers(m_supplier, services.suppliers(), supplierId);
        supplierChanged();
        if (receiptId != 0) {
            ui::selectData(m_receipt, receiptId);
            receiptChanged();
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    resize(520, sizeHint().height());
}

void ReturnDialog::supplierChanged()
{
    const QSignalBlocker blocker(m_receipt);
    m_receipt->clear();
    try {
        ReceiptFilter filter;
        filter.supplierId = m_supplier->currentData().toLongLong();
        if (filter.supplierId != 0) {
            for (const Receipt &r : m_services.receipts().list(filter)) {
                if (!r.reversed)
                    m_receipt->addItem(tr("%1, %2, invoice %3").arg(r.number(), toDateText(r.date), r.invoiceNumber), r.id);
            }
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    receiptChanged();
}

void ReturnDialog::receiptChanged()
{
    const QSignalBlocker blocker(m_line);
    m_line->clear();
    const qint64 receiptId = m_receipt->currentData().toLongLong();
    try {
        if (receiptId != 0) {
            const Receipt r = m_services.receipts().get(receiptId);
            m_creditCurrency->setText(r.currency);
            for (const ReceiptLine &l : r.lines) {
                const qint64 left = l.quantity - l.returned;
                if (left > 0)
                    m_line->addItem(tr("%1: %2 can be returned").arg(l.description, formatQuantity(left, l.unit)), l.id);
            }
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    lineChanged();
}

void ReturnDialog::lineChanged()
{
    const qint64 lineId = m_line->currentData().toLongLong();
    m_unit->clear();
    m_info->clear();
    if (lineId == 0) {
        if (m_supplier->count() > 0)
            m_info->setText(tr("Choose a delivery with something left to return."));
        return;
    }
    try {
        const Receipt r = m_services.receipts().get(m_receipt->currentData().toLongLong());
        for (const ReceiptLine &l : r.lines) {
            if (l.id != lineId)
                continue;
            m_unit->setText(l.unit.symbol);
            m_info->setText(tr("%1 arrived on %2 at %3 per pack. The credit is filled in at the price paid, after "
                               "discount and charges; change it if the supplier credits another amount.")
                                .arg(formatQuantity(l.quantity, l.unit), toDateText(r.date),
                                     formatMoney(l.price, m_services.currencies().find(r.currency), MoneyLabel::Code)));
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_creditTouched = false;
    quantityChanged();
}

void ReturnDialog::quantityChanged()
{
    if (m_creditTouched)
        return;
    const qint64 lineId = m_line->currentData().toLongLong();
    if (lineId == 0)
        return;
    try {
        const Receipt r = m_services.receipts().get(m_receipt->currentData().toLongLong());
        for (const ReceiptLine &l : r.lines) {
            if (l.id != lineId)
                continue;
            qint64 quantity = 0;
            const Ingredient ingredient = m_services.ingredients().get(l.ingredientId);
            if (parseQuantity(m_quantity->text(), ingredient.baseUnit, l.unit, &quantity) && quantity > 0)
                m_credit->setText(formatAmount(m_services.receipts().defaultCredit(lineId, quantity),
                                               m_services.currencies().find(r.currency)));
            else
                m_credit->clear();
        }
    } catch (const Error &) {
    }
}

void ReturnDialog::post()
{
    const qint64 lineId = m_line->currentData().toLongLong();
    if (lineId == 0) {
        ui::setMessage(m_message, tr("Choose the item to return."));
        return;
    }
    try {
        const Receipt r = m_services.receipts().get(m_receipt->currentData().toLongLong());
        ReturnInput in;
        in.receiptLineId = lineId;
        in.date = m_date->date();
        in.reason = m_reason->text();
        for (const ReceiptLine &l : r.lines) {
            if (l.id != lineId)
                continue;
            const Ingredient ingredient = m_services.ingredients().get(l.ingredientId);
            if (!parseQuantity(m_quantity->text(), ingredient.baseUnit, l.unit, &in.quantity) || in.quantity <= 0) {
                ui::setMessage(m_message, tr("Enter the quantity returned, such as 2 (in %1).").arg(l.unit.symbol));
                return;
            }
        }
        const Currency currency = m_services.currencies().find(r.currency);
        if (!parseMoney(m_credit->text(), currency, &in.credit) || in.credit < 0) {
            ui::setMessage(m_message, tr("Enter the credit as an amount in %1.").arg(currency.code));
            return;
        }
        if (!ui::confirm(this, tr("Post this return to %1? The stock goes out, and %2 is taken off what you owe.")
                                   .arg(r.supplierName, formatMoney(in.credit, currency, MoneyLabel::Code))))
            return;
        m_returnId = m_services.receipts().postReturn(in);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

// --- ReturnsTab ---

ReturnsTab::ReturnsTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("returnsTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("returnsTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Number") << tr("Date") << tr("Supplier") << tr("Ingredient")
                                                     << tr("Quantity") << tr("Credit") << tr("Reason") << tr("Status"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(tr("&New return..."));
    add->setObjectName(QStringLiteral("newReturn"));
    m_reverse = new QPushButton(tr("&Reverse return..."));
    m_reverse->setObjectName(QStringLiteral("reverseReturn"));
    buttons->addWidget(add);
    buttons->addWidget(m_reverse);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);
    connect(add, &QPushButton::clicked, this, &ReturnsTab::newReturn);
    connect(m_reverse, &QPushButton::clicked, this, &ReturnsTab::reverseReturn);
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &ReturnsTab::updateButtons);
    refresh();
}

void ReturnsTab::refresh()
{
    const qint64 keep = ui::selectedId(m_table);
    m_model->removeRows(0, m_model->rowCount());
    try {
        const Currency home = m_services.currencies().home();
        for (const SupplierReturn &x : m_services.receipts().returns()) {
            const Currency currency = m_services.currencies().find(x.currency);
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(x.number(), false, x.id) << ui::cell(toDateText(x.date))
                               << ui::cell(x.supplierName) << ui::cell(x.ingredientName)
                               << ui::cell(formatQuantity(x.quantity, x.unit), true)
                               << ui::cell(ui::moneyPair(currency, x.credit, home, x.creditHome), true)
                               << ui::cell(x.reason) << ui::cell(x.reversed ? tr("Reversed") : tr("Posted")));
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
    ui::selectId(m_table, keep);
    updateButtons();
}

void ReturnsTab::updateButtons()
{
    const qint64 id = ui::selectedId(m_table);
    bool can = false;
    if (id != 0) {
        try {
            can = !m_services.receipts().getReturn(id).reversed;
        } catch (const Error &) {
        }
    }
    m_reverse->setEnabled(can);
}

void ReturnsTab::newReturn()
{
    ReturnDialog dialog(m_services, 0, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    refresh();
    ui::selectId(m_table, dialog.returnId());
}

void ReturnsTab::reverseReturn()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        const SupplierReturn x = m_services.receipts().getReturn(id);
        if (!ui::confirm(this, tr("Reverse %1? The goods come back into stock and the credit is cancelled.").arg(x.number())))
            return;
        m_services.receipts().reverseReturn(id);
        ui::setMessage(m_message, tr("%1 reversed.").arg(x.number()), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

} // namespace rm
