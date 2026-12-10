#include "billstab.h"
#include "texts.h"

#include "clock.h"
#include "currencies.h"
#include "customers.h"
#include "customerspage.h"
#include "decimal.h"
#include "error.h"
#include "ingredients.h"
#include "menu.h"
#include "rooms.h"
#include "services.h"
#include "theme.h"
#include "uihelpers.h"

#include <QBrush>
#include <QComboBox>
#include <QDateEdit>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTableView>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rm {

namespace {

enum LineColumn { ColItem, ColQuantity, ColPriceA, ColPriceB, ColAmount, LineColumnCount };
enum ListColumn { ListNumber, ListPlace, ListCustomer, ListTotal, ListPaid, ListOwed, ListStatus, ListColumnCount };

const QColor kInvalid(255, 200, 200);

QPushButton *button(const QString &text, const char *name)
{
    QPushButton *b = new QPushButton(text);
    b->setObjectName(QLatin1String(name));
    b->setAutoDefault(false);
    return b;
}

QTableWidgetItem *lineItem(const QString &text, bool editable, bool number)
{
    QTableWidgetItem *item = new QTableWidgetItem(text);
    if (!editable)
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    if (number)
        item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return item;
}

} // namespace

BillsTab::BillsTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
    , m_billId(0)
    , m_number(0)
    , m_dirty(false)
    , m_loading(false)
    , m_editable(false)
    , m_invalidCells(0)
{
    setObjectName(QStringLiteral("billsTab"));
    QHBoxLayout *outer = new QHBoxLayout(this);

    // --- The day's bills ---
    QVBoxLayout *left = new QVBoxLayout;
    QHBoxLayout *dateRow = new QHBoxLayout;
    m_previous = button(QString(), "previousDay");
    m_previous->setIcon(ui::themeIcon(QStringLiteral("chevron-left"), QStringLiteral("text")));
    m_previous->setToolTip(T("billstab.previous_day"));
    m_dateEdit = ui::dateEdit(localToday(services.clock()));
    m_dateEdit->setObjectName(QStringLiteral("billDate"));
    m_next = button(QString(), "nextDay");
    m_next->setIcon(ui::themeIcon(QStringLiteral("chevron-right"), QStringLiteral("text")));
    m_next->setToolTip(T("billstab.next_day"));
    m_today = button(T("billstab.today"), "today");
    dateRow->addWidget(m_previous);
    dateRow->addWidget(m_dateEdit, 1);
    dateRow->addWidget(m_next);
    dateRow->addWidget(m_today);
    left->addLayout(dateRow);
    m_dayStatus = ui::hintLabel(QString());
    m_dayStatus->setObjectName(QStringLiteral("dayStatus"));
    m_dayStatus->setWordWrap(true);
    left->addWidget(m_dayStatus);
    m_list = ui::tableView();
    m_list->setObjectName(QStringLiteral("billsTable"));
    m_model = new QStandardItemModel(0, ListColumnCount, m_list);
    m_model->setHorizontalHeaderLabels(QStringList() << T("billstab.number") << T("billstab.place") << T("billstab.customer")
                                                     << T("billstab.total") << T("billstab.paid") << T("billstab.still_owed")
                                                     << T("billstab.status"));
    m_list->setModel(m_model);
    left->addWidget(m_list, 1);
    m_dayTotal = ui::titleLabel(QString());
    m_dayTotal->setObjectName(QStringLiteral("dayTotal"));
    m_dayTotal->setWordWrap(true);
    left->addWidget(m_dayTotal);
    m_newBill = button(T("billstab.new_bill"), "newBill");
    left->addWidget(m_newBill);
    outer->addLayout(left, 2);

    // --- The bill being entered ---
    QGroupBox *editor = new QGroupBox;
    editor->setObjectName(QStringLiteral("billEditor"));
    QVBoxLayout *right = new QVBoxLayout(editor);
    m_title = ui::headingLabel(QString());
    m_title->setObjectName(QStringLiteral("billTitle"));
    right->addWidget(m_title);

    QFormLayout *where = new QFormLayout;
    QHBoxLayout *placeRow = new QHBoxLayout;
    m_room = new QComboBox;
    m_room->setObjectName(QStringLiteral("room"));
    m_table = new QComboBox;
    m_table->setObjectName(QStringLiteral("table"));
    QLabel *tableLabel = ui::plainLabel(T("billstab.table"));
    tableLabel->setBuddy(m_table);
    placeRow->addWidget(m_room, 2);
    placeRow->addWidget(tableLabel);
    placeRow->addWidget(m_table, 1);
    where->addRow(T("billstab.room"), placeRow);
    QHBoxLayout *customerRow = new QHBoxLayout;
    m_customer = new QComboBox;
    m_customer->setObjectName(QStringLiteral("customer"));
    m_addCustomer = button(T("billstab.add_customer"), "addCustomer");
    customerRow->addWidget(m_customer, 1);
    customerRow->addWidget(m_addCustomer);
    where->addRow(T("billstab.customer_optional"), customerRow);
    right->addLayout(where);

    m_linesTable = new QTableWidget(0, LineColumnCount);
    m_linesTable->setObjectName(QStringLiteral("billLines"));
    m_linesTable->verticalHeader()->setVisible(false);
    m_linesTable->horizontalHeader()->setStretchLastSection(true);
    m_linesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_linesTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed
                                  | QAbstractItemView::AnyKeyPressed);
    m_linesTable->installEventFilter(this);
    right->addWidget(m_linesTable, 1);

    QHBoxLayout *addRow = new QHBoxLayout;
    m_dish = new QComboBox;
    m_dish->setObjectName(QStringLiteral("dish"));
    m_quantity = new QSpinBox;
    m_quantity->setObjectName(QStringLiteral("quantity"));
    m_quantity->setRange(1, 999);
    m_quantity->setToolTip(T("billstab.quantity_tip"));
    m_quantity->installEventFilter(this);
    m_addLine = button(T("billstab.add_line"), "addLine");
    m_removeLine = button(T("billstab.remove_line"), "removeLine");
    addRow->addWidget(m_dish, 3);
    addRow->addWidget(m_quantity);
    addRow->addWidget(m_addLine);
    addRow->addWidget(m_removeLine);
    right->addLayout(addRow);

    QFormLayout *money = new QFormLayout;
    m_total = ui::figureLabel();
    m_total->setObjectName(QStringLiteral("billTotal"));
    money->addRow(T("billstab.total"), m_total);
    QHBoxLayout *paidRow = new QHBoxLayout;
    m_paidA = new QLineEdit;
    m_paidA->setObjectName(QStringLiteral("paidA"));
    m_paidA->setPlaceholderText(QStringLiteral("0"));
    m_paidB = new QLineEdit;
    m_paidB->setObjectName(QStringLiteral("paidB"));
    m_paidB->setPlaceholderText(QStringLiteral("0"));
    QLabel *codeA = ui::plainLabel();
    codeA->setObjectName(QStringLiteral("codeA"));
    m_codeB = ui::plainLabel();
    m_allA = button(T("billstab.all"), "allA");
    m_allB = button(T("billstab.all"), "allB");
    paidRow->addWidget(codeA);
    paidRow->addWidget(m_paidA, 1);
    paidRow->addWidget(m_allA);
    paidRow->addSpacing(12);
    paidRow->addWidget(m_codeB);
    paidRow->addWidget(m_paidB, 1);
    paidRow->addWidget(m_allB);
    money->addRow(T("billstab.paid_now"), paidRow);
    m_owed = ui::figureLabel();
    m_owed->setObjectName(QStringLiteral("stillOwed"));
    money->addRow(T("billstab.still_owed"), m_owed);
    m_note = new QLineEdit;
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setMaxLength(500);
    money->addRow(T("billstab.note"), m_note);
    right->addLayout(money);

    QHBoxLayout *buttons = new QHBoxLayout;
    m_save = button(T("billstab.save"), "saveBill");
    m_saveNext = button(T("billstab.save_next"), "saveNext");
    m_cancelReason = new QLineEdit;
    m_cancelReason->setObjectName(QStringLiteral("cancelReason"));
    m_cancelReason->setPlaceholderText(T("billstab.cancel_reason"));
    m_cancelReason->setMaxLength(500);
    m_cancel = button(T("billstab.cancel_bill"), "cancelBill");
    buttons->addWidget(m_save);
    buttons->addWidget(m_saveNext);
    buttons->addStretch(1);
    buttons->addWidget(m_cancelReason, 2);
    buttons->addWidget(m_cancel);
    right->addLayout(buttons);
    m_message = ui::messageLabel();
    right->addWidget(m_message);
    outer->addWidget(editor, 3);

    connect(m_previous, &QPushButton::clicked, this, [this]() { goToDate(m_date.addDays(-1)); });
    connect(m_next, &QPushButton::clicked, this, [this]() { goToDate(m_date.addDays(1)); });
    connect(m_today, &QPushButton::clicked, this, [this]() { goToDate(localToday(m_services.clock())); });
    connect(m_dateEdit, &QDateEdit::dateChanged, this, [this](const QDate &d) {
        if (!m_loading)
            goToDate(d);
    });
    // The selection, not the current row: a click moves the current row before it selects, so reading the
    // selection then would give the bill chosen before.
    connect(m_list->selectionModel(), &QItemSelectionModel::selectionChanged, this, &BillsTab::billChosen);
    connect(m_newBill, &QPushButton::clicked, this, &BillsTab::newBill);
    connect(m_room, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &BillsTab::roomChanged);
    connect(m_table, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &BillsTab::edited);
    connect(m_customer, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &BillsTab::edited);
    connect(m_addCustomer, &QPushButton::clicked, this, &BillsTab::addCustomer);
    connect(m_linesTable, &QTableWidget::itemChanged, this, &BillsTab::lineEdited);
    connect(m_addLine, &QPushButton::clicked, this, &BillsTab::addLine);
    connect(m_removeLine, &QPushButton::clicked, this, &BillsTab::removeLine);
    connect(m_paidA, &QLineEdit::textEdited, this, &BillsTab::edited);
    connect(m_paidB, &QLineEdit::textEdited, this, &BillsTab::edited);
    connect(m_note, &QLineEdit::textEdited, this, &BillsTab::edited);
    connect(m_allA, &QPushButton::clicked, this, [this]() {
        const BillDue due = billDue(totalOf(m_lines, true), totalOf(m_lines, false), 0, 0);
        m_paidA->setText(formatAmount(due.a, m_services.currencies().home()));
        m_paidB->clear();
        edited();
    });
    connect(m_allB, &QPushButton::clicked, this, [this]() {
        const BillDue due = billDue(totalOf(m_lines, true), totalOf(m_lines, false), 0, 0);
        m_paidB->setText(formatAmount(due.b, m_services.currencies().second()));
        m_paidA->clear();
        edited();
    });
    connect(m_save, &QPushButton::clicked, this, &BillsTab::save);
    connect(m_saveNext, &QPushButton::clicked, this, &BillsTab::saveNext);
    connect(m_cancel, &QPushButton::clicked, this, &BillsTab::cancelBill);

    m_date = localToday(services.clock());
    refresh();
    newBill();
}

qint64 BillsTab::totalOf(const QList<BillLine> &lines, bool inA)
{
    qint64 sum = 0;
    for (const BillLine &line : lines)
        sum = checkedAdd(sum, inA ? line.amountA() : line.amountB());
    return sum;
}

void BillsTab::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!m_dirty)
        refresh();
}

QString BillsTab::totalText() const
{
    return m_total->text();
}

QString BillsTab::owedText() const
{
    return m_owed->text();
}

QString BillsTab::messageText() const
{
    return m_message->text();
}

// --- The day ---

void BillsTab::refresh()
{
    const QDate today = localToday(m_services.clock());
    // FR-B3: clerks work on today's bills only, unless an admin has allowed them earlier days.
    const bool admin = m_services.account().may(QStringLiteral("earlier_days"));
    if (!admin)
        m_date = today;
    m_loading = true;
    m_dateEdit->setMaximumDate(today);
    m_dateEdit->setDate(m_date);
    m_loading = false;
    m_dateEdit->setEnabled(admin);
    m_previous->setEnabled(admin);
    m_next->setEnabled(admin && m_date < today);
    m_today->setEnabled(admin);
    try {
        const Currency home = m_services.currencies().home();
        const Currency second = m_services.currencies().second();
        findChild<QLabel *>(QStringLiteral("codeA"))->setText(home.code);
        m_codeB->setText(second.code);
        m_codeB->setVisible(second.isValid());
        m_paidB->setVisible(second.isValid());
        m_allB->setVisible(second.isValid());
        m_allA->setText(T("billstab.all_in").arg(home.code));
        m_allB->setText(T("billstab.all_in").arg(second.code));
        m_linesTable->setHorizontalHeaderLabels(QStringList() << T("billstab.item") << T("billstab.quantity")
                                                              << T("billstab.price_in").arg(home.code)
                                                              << T("billstab.price_in").arg(second.code)
                                                              << T("billstab.amount"));
        m_linesTable->setColumnHidden(ColPriceB, !second.isValid());
        const QString locked = m_services.bills().whyLocked(m_date);
        m_dayStatus->setText(locked);
        m_dayStatus->setVisible(!locked.isEmpty());
        m_newBill->setEnabled(locked.isEmpty());
        if (!m_dirty) {
            fillRooms(m_room->currentData().toLongLong(), m_table->currentData().toLongLong());
            fillCustomers(m_customer->currentData().toLongLong());
        }
        fillDishes();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    fillList();
}

void BillsTab::fillList()
{
    const qint64 keep = m_billId;
    m_model->removeRows(0, m_model->rowCount());
    try {
        qint64 totalA = 0, totalB = 0;
        int count = 0;
        const QColor grey = palette().color(QPalette::Disabled, QPalette::Text);
        for (const Bill &b : m_services.bills().bills(m_date)) {
            const BillDue due = b.due();
            QString status = b.cancelled ? T("billstab.cancelled") : due.settled ? T("billstab.paid_status") : T("billstab.owes");
            QList<QStandardItem *> row;
            row << ui::cell(QString::number(b.number), true, b.id) << ui::cell(b.place()) << ui::cell(b.customerName)
                << ui::cell(m_services.currencies().bothNative(b.totalA, b.totalB), true)
                << ui::cell(m_services.currencies().bothNative(b.paidA(), b.paidB()), true)
                << ui::cell(due.settled || b.cancelled ? QString() : m_services.currencies().bothNative(due.a, due.b), true)
                << ui::cell(status);
            row.at(ListStatus)->setForeground(
                ui::themeColor(due.settled ? QStringLiteral("success") : QStringLiteral("warning")));
            row.at(ListOwed)->setForeground(ui::themeColor(QStringLiteral("danger")));
            if (b.cancelled) {
                for (QStandardItem *item : row)
                    item->setForeground(grey);
            } else {
                totalA = checkedAdd(totalA, b.totalA);
                totalB = checkedAdd(totalB, b.totalB);
                ++count;
            }
            m_model->appendRow(row);
        }
        m_dayTotal->setText(T("billstab.day_total", count).arg(m_services.currencies().bothNative(totalA, totalB)));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_list->resizeColumnsToContents();
    if (keep != 0) {
        const QSignalBlocker blocker(m_list->selectionModel());
        ui::selectId(m_list, keep);
    }
}

bool BillsTab::askToLeave()
{
    return !m_dirty || ui::confirm(this, T("billstab.unsaved_question"));
}

bool BillsTab::goToDate(const QDate &date)
{
    const QDate today = localToday(m_services.clock());
    if (!date.isValid() || date > today || date == m_date || !m_services.account().may(QStringLiteral("earlier_days"))) {
        m_loading = true;
        m_dateEdit->setDate(m_date);
        m_loading = false;
        return date == m_date;
    }
    if (!askToLeave()) {
        m_loading = true;
        m_dateEdit->setDate(m_date);
        m_loading = false;
        return false;
    }
    m_date = date;
    setDirty(false);
    refresh();
    newBill();
    return true;
}

void BillsTab::billChosen()
{
    const qint64 id = ui::selectedId(m_list);
    if (id == 0 || id == m_billId)
        return;
    if (!openBill(id)) {
        const QSignalBlocker blocker(m_list->selectionModel());
        if (m_billId != 0)
            ui::selectId(m_list, m_billId);
        else
            m_list->clearSelection();
    }
}

bool BillsTab::openBill(qint64 id)
{
    if (!askToLeave())
        return false;
    try {
        load(m_services.bills().bill(id));
        ui::setMessage(m_message, QString());
        const QSignalBlocker blocker(m_list->selectionModel());
        ui::selectId(m_list, id);
        return true;
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    return false;
}

// --- The editor ---

void BillsTab::newBill()
{
    if (!askToLeave())
        return;
    Bill b;
    b.date = m_date;
    load(b);
    ui::setMessage(m_message, QString());
    {
        const QSignalBlocker blocker(m_list->selectionModel());
        m_list->clearSelection();
    }
    if (m_editable)
        m_room->setFocus();
}

void BillsTab::load(const Bill &b)
{
    m_loading = true;
    m_billId = b.id;
    m_lines = b.lines;
    m_invalidCells = 0;
    QString locked;
    try {
        m_number = b.id != 0 ? b.number : m_services.bills().nextNumber(m_date);
        locked = m_services.bills().whyLocked(m_date);
        fillRooms(b.roomId, b.tableId);
        fillCustomers(b.customerId);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    if (b.cancelled)
        m_title->setText(T("billstab.bill_cancelled").arg(b.number).arg(b.cancelReason));
    else if (b.id == 0)
        m_title->setText(T("billstab.new_bill_number").arg(m_number));
    else
        m_title->setText(T("billstab.bill_number").arg(b.number));
    try {
        m_paidA->setText(b.paidNowA != 0 ? formatAmount(b.paidNowA, m_services.currencies().home()) : QString());
        m_paidB->setText(b.paidNowB != 0 ? formatAmount(b.paidNowB, m_services.currencies().second()) : QString());
    } catch (const Error &) {
    }
    m_note->setText(b.note);
    m_cancelReason->clear();
    showLines();
    setEditable(locked.isEmpty() && !b.cancelled);
    m_cancel->setEnabled(m_editable && b.id != 0);
    m_cancelReason->setEnabled(m_editable && b.id != 0);
    m_loading = false;
    setDirty(false);
    updateTotals();
}

void BillsTab::setEditable(bool editable)
{
    m_editable = editable;
    QWidget *const widgets[] = { m_room,    m_table,      m_customer, m_addCustomer, m_dish,
                                 m_quantity, m_addLine,   m_removeLine, m_paidA,     m_paidB,
                                 m_allA,     m_allB,      m_note,       m_save,      m_saveNext };
    for (QWidget *w : widgets)
        w->setEnabled(editable);
}

void BillsTab::fillRooms(qint64 roomId, qint64 tableId)
{
    const bool wasLoading = m_loading;
    m_loading = true;
    {
        const QSignalBlocker blocker(m_room);
        m_room->clear();
        m_room->addItem(T("billstab.no_room"), 0);
        for (const Room &room : m_services.rooms().rooms(true)) {
            if (room.active || room.id == roomId)
                m_room->addItem(room.name, room.id);
        }
        ui::selectData(m_room, roomId);
    }
    fillTables(tableId);
    m_loading = wasLoading;
}

void BillsTab::fillTables(qint64 tableId)
{
    const QSignalBlocker blocker(m_table);
    m_table->clear();
    m_table->addItem(T("billstab.no_table"), 0);
    const qint64 room = m_room->currentData().toLongLong();
    if (room != 0) {
        try {
            for (const DiningTable &table : m_services.rooms().tables(room, true)) {
                if (table.active || table.id == tableId)
                    m_table->addItem(table.name, table.id);
            }
        } catch (const Error &e) {
            ui::setMessage(m_message, e.message());
        }
    }
    ui::selectData(m_table, tableId);
    m_table->setEnabled(m_editable && room != 0);
}

void BillsTab::roomChanged()
{
    fillTables(0);
    edited();
}

void BillsTab::fillCustomers(qint64 select)
{
    const QSignalBlocker blocker(m_customer);
    m_customer->clear();
    m_customer->addItem(T("billstab.no_customer"), 0);
    for (const Customer &c : m_services.customers().customers(true)) {
        if (c.active || c.id == select)
            m_customer->addItem(c.label(), c.id);
    }
    ui::selectData(m_customer, select);
}

void BillsTab::fillDishes()
{
    const qint64 keep = m_dish->currentData().toLongLong();
    const QSignalBlocker blocker(m_dish);
    m_dish->clear();
    m_dish->addItem(T("billstab.choose_dish"), 0);
    for (const Dish &d : m_services.menu().dishes(false))
        m_dish->addItem(T("billstab.dish_and_price").arg(d.name, m_services.currencies().bothNative(d.price, d.priceB)), d.id);
    m_dish->addItem(T("billstab.extra_charge_item"), kExtraCharge);
    ui::selectData(m_dish, keep);
}

void BillsTab::addCustomer()
{
    CustomerDialog dialog(m_services, 0, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    fillCustomers(dialog.customerId());
    edited();
}

// --- Lines ---

void BillsTab::showLines()
{
    const bool wasLoading = m_loading;
    m_loading = true;
    const int current = m_linesTable->currentRow();
    m_linesTable->setRowCount(0);
    try {
        const Currency home = m_services.currencies().home();
        const Currency second = m_services.currencies().second();
        const bool prices = m_services.bills().canChangePrices();
        for (const BillLine &line : m_lines) {
            const int row = m_linesTable->rowCount();
            m_linesTable->insertRow(row);
            const bool priceEditable = m_editable && (prices || line.isExtra());
            m_linesTable->setItem(row, ColItem, lineItem(line.description, m_editable && line.isExtra(), false));
            m_linesTable->setItem(row, ColQuantity, lineItem(QString::number(line.quantity), m_editable, true));
            m_linesTable->setItem(row, ColPriceA, lineItem(formatAmount(line.priceA, home), priceEditable, true));
            m_linesTable->setItem(row, ColPriceB,
                                  lineItem(second.isValid() ? formatAmount(line.priceB, second) : QString(), priceEditable, true));
            m_linesTable->setItem(row, ColAmount,
                                  lineItem(m_services.currencies().bothNative(line.amountA(), line.amountB()), false, true));
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_invalidCells = 0;
    m_linesTable->resizeColumnsToContents();
    if (current >= 0 && current < m_linesTable->rowCount())
        m_linesTable->setCurrentCell(current, ColQuantity);
    m_loading = wasLoading;
}

void BillsTab::addLine()
{
    if (!m_editable)
        return;
    const qint64 choice = m_dish->currentData().toLongLong();
    if (choice == 0) {
        ui::setMessage(m_message, T("billstab.choose_dish_first"));
        m_dish->setFocus();
        return;
    }
    const qint64 quantity = m_quantity->value();
    int row = -1;
    try {
        if (choice == kExtraCharge) {
            BillLine extra;
            extra.description = T("billstab.extra_charge");
            extra.quantity = quantity;
            m_lines << extra;
            row = m_lines.size() - 1;
        } else {
            const BillLine line = m_services.bills().dishLine(choice, quantity);
            // The same dish at the same prices goes on one line.
            for (int i = 0; i < m_lines.size(); ++i) {
                const BillLine &other = m_lines.at(i);
                if (other.dishId == line.dishId && other.priceA == line.priceA && other.priceB == line.priceB) {
                    m_lines[i].quantity += quantity;
                    row = i;
                }
            }
            if (row < 0) {
                m_lines << line;
                row = m_lines.size() - 1;
            }
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    showLines();
    setDirty(true);
    updateTotals();
    ui::setMessage(m_message, QString());
    m_quantity->setValue(1);
    if (choice == kExtraCharge) {
        // Say what the extra charge is for, then its price.
        m_linesTable->setFocus();
        m_linesTable->setCurrentCell(row, ColItem);
        m_linesTable->editItem(m_linesTable->item(row, ColItem));
    } else {
        m_linesTable->setCurrentCell(row, ColQuantity);
        ui::selectData(m_dish, 0);
        m_dish->setFocus();
    }
}

void BillsTab::removeLine()
{
    if (!m_editable)
        return;
    const int row = m_linesTable->currentRow();
    if (row < 0 || row >= m_lines.size()) {
        ui::setMessage(m_message, T("billstab.choose_line"));
        return;
    }
    m_lines.removeAt(row);
    showLines();
    if (!m_lines.isEmpty())
        m_linesTable->setCurrentCell(qMin(row, m_lines.size() - 1), ColQuantity);
    setDirty(true);
    updateTotals();
}

void BillsTab::changeQuantity(int delta)
{
    const int row = m_linesTable->currentRow();
    if (!m_editable || row < 0 || row >= m_lines.size())
        return;
    const qint64 quantity = m_lines.at(row).quantity + delta;
    if (quantity < 1)
        return;
    m_lines[row].quantity = quantity;
    showLines();
    m_linesTable->setCurrentCell(row, ColQuantity);
    setDirty(true);
    updateTotals();
}

void BillsTab::lineEdited(QTableWidgetItem *item)
{
    if (m_loading)
        return;
    const int row = item->row();
    if (row < 0 || row >= m_lines.size())
        return;
    BillLine &line = m_lines[row];
    bool ok = true;
    const QString text = item->text().trimmed();
    try {
        switch (item->column()) {
        case ColItem:
            line.description = text;
            ok = !text.isEmpty();
            break;
        case ColQuantity: {
            qint64 quantity = 0;
            ok = parseScaled(text, 0, &quantity) && quantity >= 1;
            if (ok)
                line.quantity = quantity;
            break;
        }
        case ColPriceA: {
            qint64 price = 0;
            ok = parseMoney(text, m_services.currencies().home(), &price) && price >= 0;
            if (ok)
                line.priceA = price;
            break;
        }
        case ColPriceB: {
            qint64 price = 0;
            ok = parseMoney(text, m_services.currencies().second(), &price) && price >= 0;
            if (ok)
                line.priceB = price;
            break;
        }
        default:
            return;
        }
    } catch (const Error &) {
        ok = false;
    }
    m_loading = true;
    item->setBackground(ok ? QBrush() : QBrush(kInvalid));
    m_linesTable->item(row, ColAmount)->setText(m_services.currencies().bothNative(line.amountA(), line.amountB()));
    m_loading = false;
    int invalid = 0;
    for (int r = 0; r < m_linesTable->rowCount(); ++r) {
        for (int c = 0; c < ColAmount; ++c) {
            QTableWidgetItem *cell = m_linesTable->item(r, c);
            if (cell && cell->background().color() == kInvalid)
                ++invalid;
        }
    }
    m_invalidCells = invalid;
    if (!ok)
        ui::setMessage(m_message, T("billstab.check_line"));
    else if (invalid == 0)
        ui::setMessage(m_message, QString());
    setDirty(true);
    updateTotals();
}

bool BillsTab::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        QKeyEvent *key = static_cast<QKeyEvent *>(event);
        const Qt::KeyboardModifiers mods = key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier);
        if (watched == m_quantity && mods == Qt::NoModifier
            && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter)) {
            addLine();
            return true;
        }
        // While a cell is being edited, its keys go to the editor, not here.
        if (watched == m_linesTable) {
            if (mods == Qt::NoModifier && key->key() == Qt::Key_Delete) {
                removeLine();
                return true;
            }
            // Ctrl and + or -: the quantity of the line the cursor is on, from any of its cells.
            if (mods == Qt::ControlModifier) {
                if (key->key() == Qt::Key_Plus || key->key() == Qt::Key_Equal) {
                    changeQuantity(1);
                    return true;
                }
                if (key->key() == Qt::Key_Minus || key->key() == Qt::Key_Underscore) {
                    changeQuantity(-1);
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

// --- Totals and saving ---

bool BillsTab::readPaid(qint64 *a, qint64 *b) const
{
    *a = 0;
    *b = 0;
    const QString textA = m_paidA->text().trimmed();
    const QString textB = m_paidB->text().trimmed();
    if (!textA.isEmpty() && (!parseMoney(textA, m_services.currencies().home(), a) || *a < 0))
        return false;
    if (!textB.isEmpty()) {
        const Currency second = m_services.currencies().second();
        if (!second.isValid() || !parseMoney(textB, second, b) || *b < 0)
            return false;
    }
    return true;
}

void BillsTab::updateTotals()
{
    try {
        const qint64 totalA = totalOf(m_lines, true);
        const qint64 totalB = totalOf(m_lines, false);
        m_total->setText(m_services.currencies().bothNative(totalA, totalB));
        qint64 paidA = 0, paidB = 0;
        if (!readPaid(&paidA, &paidB)) {
            setOwed(T("billstab.check_paid"), "owing");
            return;
        }
        // A saved bill may also have been paid by customer payments since.
        if (m_billId != 0) {
            const Bill saved = m_services.bills().bill(m_billId);
            paidA = checkedAdd(paidA, saved.paidLaterA);
            paidB = checkedAdd(paidB, saved.paidLaterB);
        }
        const BillDue due = billDue(totalA, totalB, paidA, paidB);
        if (due.overpaid)
            setOwed(T("billstab.paid_too_much"), "owing");
        else if (due.settled)
            setOwed(T("billstab.nothing_owed"), "settled");
        else
            setOwed(m_services.currencies().bothNative(due.a, due.b), "owing");
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void BillsTab::setOwed(const QString &text, const char *state)
{
    m_owed->setText(text);
    if (m_owed->property("state").toString() != QLatin1String(state)) {
        m_owed->setProperty("state", QLatin1String(state));
        ui::repolish(m_owed);
    }
}

void BillsTab::edited()
{
    if (m_loading)
        return;
    setDirty(true);
    updateTotals();
}

void BillsTab::setDirty(bool dirty)
{
    m_dirty = dirty;
}

bool BillsTab::save()
{
    if (!m_editable)
        return false;
    if (m_invalidCells > 0) {
        ui::setMessage(m_message, T("billstab.check_line"));
        return false;
    }
    BillInput in;
    in.id = m_billId;
    in.date = m_date;
    in.roomId = m_room->currentData().toLongLong();
    in.tableId = m_table->currentData().toLongLong();
    in.customerId = m_customer->currentData().toLongLong();
    in.lines = m_lines;
    in.note = m_note->text();
    if (!readPaid(&in.paidNowA, &in.paidNowB)) {
        ui::setMessage(m_message, T("billstab.check_paid"));
        m_paidA->setFocus();
        return false;
    }
    if (m_lines.isEmpty()) {
        ui::setMessage(m_message, T("bills.no_lines"));
        m_dish->setFocus();
        return false;
    }
    try {
        // FR-B4: an unpaid bill names who owes it; the cursor goes there.
        qint64 laterA = 0, laterB = 0;
        if (m_billId != 0) {
            const Bill saved = m_services.bills().bill(m_billId);
            laterA = saved.customerId == in.customerId ? saved.paidLaterA : 0;
            laterB = saved.customerId == in.customerId ? saved.paidLaterB : 0;
        }
        const BillDue due = billDue(totalOf(m_lines, true), totalOf(m_lines, false), checkedAdd(in.paidNowA, laterA),
                                    checkedAdd(in.paidNowB, laterB));
        if (!due.settled && in.customerId == 0) {
            ui::setMessage(m_message, T("bills.unpaid_needs_customer"));
            m_customer->setFocus();
            return false;
        }
        ui::BusyCursor busy;
        const qint64 id = m_services.bills().save(in);
        const Bill saved = m_services.bills().bill(id);

        // FR-I7: stock taken below zero is flagged, never blocked.
        QSet<qint64> used;
        for (const BillLine &line : saved.lines) {
            if (line.isExtra())
                continue;
            const QMap<qint64, qint64> ingredients =
                m_services.menu().ingredientsUsed(m_services.menu().dish(line.dishId), 1);
            for (auto it = ingredients.constBegin(); it != ingredients.constEnd(); ++it)
                used.insert(it.key());
        }
        QStringList belowZero;
        for (qint64 ingredient : used) {
            const Ingredient i = m_services.ingredients().get(ingredient);
            if (i.onHand < 0)
                belowZero << i.name;
        }
        belowZero.sort(Qt::CaseInsensitive);

        setDirty(false);
        load(saved);
        fillList();
        if (belowZero.isEmpty())
            ui::setMessage(m_message, T("billstab.saved").arg(saved.number), false);
        else
            ui::setMessage(m_message, T("billstab.saved_below_zero").arg(saved.number).arg(belowZero.join(QStringLiteral(", "))));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return false;
    }
    return true;
}

bool BillsTab::saveNext()
{
    if (!save())
        return false;
    const QString message = m_message->text();
    newBill();
    ui::setMessage(m_message, message, false);
    return true;
}

void BillsTab::cancelBill()
{
    if (m_billId == 0 || !m_editable)
        return;
    if (m_cancelReason->text().trimmed().isEmpty()) {
        ui::setMessage(m_message, T("bills.cancel_reason"));
        m_cancelReason->setFocus();
        return;
    }
    if (!ui::confirm(this, T("billstab.cancel_question").arg(m_number)))
        return;
    try {
        m_services.bills().cancel(m_billId, m_cancelReason->text());
        const Bill cancelled = m_services.bills().bill(m_billId);
        setDirty(false);
        load(cancelled);
        fillList();
        ui::setMessage(m_message, T("billstab.cancelled_message").arg(cancelled.number), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

} // namespace rm
