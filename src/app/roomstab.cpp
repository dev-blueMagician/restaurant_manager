#include "roomstab.h"
#include "texts.h"

#include "error.h"
#include "rooms.h"
#include "services.h"
#include "uihelpers.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace rm {

namespace {

const int RoleId = Qt::UserRole;
const int RoleActive = Qt::UserRole + 1;

QPushButton *button(const QString &text, const char *name)
{
    QPushButton *b = new QPushButton(text);
    b->setObjectName(QLatin1String(name));
    return b;
}

QListWidgetItem *listItem(const QString &text, qint64 id, bool active, const QPalette &palette)
{
    QListWidgetItem *item = new QListWidgetItem(active ? text : T("roomstab.inactive").arg(text));
    item->setData(RoleId, id);
    item->setData(RoleActive, active);
    if (!active)
        item->setForeground(palette.color(QPalette::Disabled, QPalette::Text));
    return item;
}

void selectRow(QListWidget *list, qint64 id)
{
    for (int i = 0; i < list->count(); ++i) {
        if (list->item(i)->data(RoleId).toLongLong() == id) {
            list->setCurrentRow(i);
            return;
        }
    }
}

} // namespace

RoomsTab::RoomsTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("roomsTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *columns = new QHBoxLayout;

    // Rooms.
    QVBoxLayout *left = new QVBoxLayout;
    left->addWidget(ui::titleLabel(T("roomstab.rooms")));
    m_rooms = new QListWidget;
    m_rooms->setObjectName(QStringLiteral("rooms"));
    left->addWidget(m_rooms, 1);
    QHBoxLayout *roomNameRow = new QHBoxLayout;
    QLabel *roomLabel = ui::plainLabel(T("roomstab.name"));
    m_roomName = new QLineEdit;
    m_roomName->setObjectName(QStringLiteral("roomName"));
    m_roomName->setMaxLength(64);
    m_roomName->setPlaceholderText(T("roomstab.room_example"));
    roomLabel->setBuddy(m_roomName);
    roomNameRow->addWidget(roomLabel);
    roomNameRow->addWidget(m_roomName, 1);
    left->addLayout(roomNameRow);
    QGridLayout *roomButtons = new QGridLayout;
    QPushButton *addRoom = button(T("roomstab.add"), "addRoom");
    QPushButton *renameRoom = button(T("roomstab.rename"), "renameRoom");
    QPushButton *roomUp = button(T("roomstab.move_up"), "roomUp");
    QPushButton *roomDown = button(T("roomstab.move_down"), "roomDown");
    m_toggleRoom = button(T("roomstab.deactivate"), "toggleRoom");
    QPushButton *deleteRoom = button(T("roomstab.delete"), "deleteRoom");
    roomButtons->addWidget(addRoom, 0, 0);
    roomButtons->addWidget(renameRoom, 0, 1);
    roomButtons->addWidget(roomUp, 0, 2);
    roomButtons->addWidget(roomDown, 1, 0);
    roomButtons->addWidget(m_toggleRoom, 1, 1);
    roomButtons->addWidget(deleteRoom, 1, 2);
    left->addLayout(roomButtons);
    columns->addLayout(left, 1);

    // The chosen room's tables.
    QVBoxLayout *right = new QVBoxLayout;
    m_tablesTitle = ui::titleLabel(T("roomstab.tables"));
    right->addWidget(m_tablesTitle);
    m_tables = new QListWidget;
    m_tables->setObjectName(QStringLiteral("tables"));
    right->addWidget(m_tables, 1);
    QHBoxLayout *tableRow = new QHBoxLayout;
    QLabel *tableLabel = ui::plainLabel(T("roomstab.name"));
    m_tableName = new QLineEdit;
    m_tableName->setObjectName(QStringLiteral("tableName"));
    m_tableName->setMaxLength(32);
    m_tableName->setPlaceholderText(T("roomstab.table_example"));
    tableLabel->setBuddy(m_tableName);
    QLabel *seatsLabel = ui::plainLabel(T("roomstab.seats"));
    m_seats = new QSpinBox;
    m_seats->setObjectName(QStringLiteral("seats"));
    m_seats->setRange(0, 999);
    m_seats->setSpecialValueText(T("roomstab.seats_not_given"));
    seatsLabel->setBuddy(m_seats);
    tableRow->addWidget(tableLabel);
    tableRow->addWidget(m_tableName, 1);
    tableRow->addWidget(seatsLabel);
    tableRow->addWidget(m_seats);
    right->addLayout(tableRow);
    QGridLayout *tableButtons = new QGridLayout;
    QPushButton *addTable = button(T("roomstab.add"), "addTable");
    QPushButton *changeTable = button(T("roomstab.change"), "changeTable");
    QPushButton *tableUp = button(T("roomstab.move_up"), "tableUp");
    QPushButton *tableDown = button(T("roomstab.move_down"), "tableDown");
    m_toggleTable = button(T("roomstab.deactivate"), "toggleTable");
    QPushButton *deleteTable = button(T("roomstab.delete"), "deleteTable");
    tableButtons->addWidget(addTable, 0, 0);
    tableButtons->addWidget(changeTable, 0, 1);
    tableButtons->addWidget(tableUp, 0, 2);
    tableButtons->addWidget(tableDown, 1, 0);
    tableButtons->addWidget(m_toggleTable, 1, 1);
    tableButtons->addWidget(deleteTable, 1, 2);
    right->addLayout(tableButtons);
    columns->addLayout(right, 1);
    layout->addLayout(columns, 1);

    QLabel *hint = ui::hintLabel(T("roomstab.hint"));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_rooms, &QListWidget::currentRowChanged, this, &RoomsTab::roomChosen);
    connect(m_tables, &QListWidget::currentRowChanged, this, &RoomsTab::tableChosen);
    connect(addRoom, &QPushButton::clicked, this, &RoomsTab::addRoom);
    connect(m_roomName, &QLineEdit::returnPressed, this, &RoomsTab::addRoom);
    connect(renameRoom, &QPushButton::clicked, this, &RoomsTab::renameRoom);
    connect(roomUp, &QPushButton::clicked, this, [this]() { moveRoom(-1); });
    connect(roomDown, &QPushButton::clicked, this, [this]() { moveRoom(1); });
    connect(m_toggleRoom, &QPushButton::clicked, this, &RoomsTab::toggleRoom);
    connect(deleteRoom, &QPushButton::clicked, this, &RoomsTab::deleteRoom);
    connect(addTable, &QPushButton::clicked, this, &RoomsTab::addTable);
    connect(m_tableName, &QLineEdit::returnPressed, this, &RoomsTab::addTable);
    connect(changeTable, &QPushButton::clicked, this, &RoomsTab::changeTable);
    connect(tableUp, &QPushButton::clicked, this, [this]() { moveTable(-1); });
    connect(tableDown, &QPushButton::clicked, this, [this]() { moveTable(1); });
    connect(m_toggleTable, &QPushButton::clicked, this, &RoomsTab::toggleTable);
    connect(deleteTable, &QPushButton::clicked, this, &RoomsTab::deleteTable);

    refresh();
}

qint64 RoomsTab::roomId() const
{
    QListWidgetItem *item = m_rooms->currentItem();
    return item ? item->data(RoleId).toLongLong() : 0;
}

qint64 RoomsTab::tableId() const
{
    QListWidgetItem *item = m_tables->currentItem();
    return item ? item->data(RoleId).toLongLong() : 0;
}

void RoomsTab::refresh()
{
    const qint64 keep = roomId();
    const QSignalBlocker blocker(m_rooms);
    m_rooms->clear();
    try {
        for (const Room &room : m_services.rooms().rooms(true))
            m_rooms->addItem(listItem(room.name, room.id, room.active, palette()));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    selectRow(m_rooms, keep);
    if (m_rooms->currentRow() < 0 && m_rooms->count() > 0)
        m_rooms->setCurrentRow(0);
    roomChosen();
}

void RoomsTab::roomChosen()
{
    QListWidgetItem *item = m_rooms->currentItem();
    m_toggleRoom->setText(!item || item->data(RoleActive).toBool() ? T("roomstab.deactivate") : T("roomstab.activate"));
    if (item) {
        const QString text = item->text();
        try {
            m_roomName->setText(m_services.rooms().room(roomId()).name);
            m_tablesTitle->setText(T("roomstab.tables_of").arg(m_roomName->text()));
        } catch (const Error &) {
            m_tablesTitle->setText(T("roomstab.tables_of").arg(text));
        }
    } else {
        m_tablesTitle->setText(T("roomstab.tables"));
    }
    fillTables(0);
}

void RoomsTab::fillTables(qint64 select)
{
    const QSignalBlocker blocker(m_tables);
    m_tables->clear();
    const qint64 room = roomId();
    if (room != 0) {
        try {
            for (const DiningTable &table : m_services.rooms().tables(room, true)) {
                QString text = table.name;
                if (table.seats > 0)
                    text = T("roomstab.table_with_seats", table.seats).arg(table.name);
                m_tables->addItem(listItem(text, table.id, table.active, palette()));
            }
        } catch (const Error &e) {
            ui::setMessage(m_message, e.message());
        }
    }
    selectRow(m_tables, select);
    tableChosen();
}

void RoomsTab::tableChosen()
{
    QListWidgetItem *item = m_tables->currentItem();
    m_toggleTable->setText(!item || item->data(RoleActive).toBool() ? T("roomstab.deactivate") : T("roomstab.activate"));
    if (!item)
        return;
    try {
        const DiningTable table = m_services.rooms().table(tableId());
        m_tableName->setText(table.name);
        m_seats->setValue(table.seats);
    } catch (const Error &) {
    }
}

void RoomsTab::addRoom()
{
    try {
        const qint64 id = m_services.rooms().addRoom(m_roomName->text());
        ui::setMessage(m_message, T("roomstab.room_added"), false);
        refresh();
        selectRow(m_rooms, id);
        m_tableName->setFocus();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void RoomsTab::renameRoom()
{
    if (roomId() == 0) {
        ui::setMessage(m_message, T("roomstab.choose_room"));
        return;
    }
    try {
        m_services.rooms().renameRoom(roomId(), m_roomName->text());
        ui::setMessage(m_message, T("roomstab.room_renamed"), false);
        refresh();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void RoomsTab::moveRoom(int delta)
{
    if (roomId() == 0)
        return;
    try {
        m_services.rooms().moveRoom(roomId(), delta);
        refresh();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void RoomsTab::toggleRoom()
{
    QListWidgetItem *item = m_rooms->currentItem();
    if (!item) {
        ui::setMessage(m_message, T("roomstab.choose_room"));
        return;
    }
    try {
        m_services.rooms().setRoomActive(roomId(), !item->data(RoleActive).toBool());
        ui::setMessage(m_message, QString());
        refresh();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void RoomsTab::deleteRoom()
{
    const qint64 id = roomId();
    if (id == 0) {
        ui::setMessage(m_message, T("roomstab.choose_room"));
        return;
    }
    try {
        const Room room = m_services.rooms().room(id);
        if (m_services.rooms().isRoomUsed(id)) {
            ui::setMessage(m_message, T("rooms.room_used"));
            return;
        }
        if (!ui::confirm(this, T("roomstab.delete_room_question").arg(room.name)))
            return;
        m_services.rooms().removeRoom(id);
        ui::setMessage(m_message, T("roomstab.room_deleted"), false);
        refresh();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void RoomsTab::addTable()
{
    if (roomId() == 0) {
        ui::setMessage(m_message, T("roomstab.choose_room"));
        return;
    }
    try {
        const qint64 id = m_services.rooms().addTable(roomId(), m_tableName->text(), m_seats->value());
        ui::setMessage(m_message, T("roomstab.table_added"), false);
        fillTables(id);
        // Ready for the next table.
        m_tableName->clear();
        m_tableName->setFocus();
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void RoomsTab::changeTable()
{
    const qint64 id = tableId();
    if (id == 0) {
        ui::setMessage(m_message, T("roomstab.choose_table"));
        return;
    }
    try {
        m_services.rooms().updateTable(id, m_tableName->text(), m_seats->value());
        ui::setMessage(m_message, T("roomstab.table_changed"), false);
        fillTables(id);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void RoomsTab::moveTable(int delta)
{
    const qint64 id = tableId();
    if (id == 0)
        return;
    try {
        m_services.rooms().moveTable(id, delta);
        fillTables(id);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void RoomsTab::toggleTable()
{
    QListWidgetItem *item = m_tables->currentItem();
    if (!item) {
        ui::setMessage(m_message, T("roomstab.choose_table"));
        return;
    }
    const qint64 id = tableId();
    try {
        m_services.rooms().setTableActive(id, !item->data(RoleActive).toBool());
        ui::setMessage(m_message, QString());
        fillTables(id);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void RoomsTab::deleteTable()
{
    const qint64 id = tableId();
    if (id == 0) {
        ui::setMessage(m_message, T("roomstab.choose_table"));
        return;
    }
    try {
        m_services.rooms().removeTable(id);
        ui::setMessage(m_message, T("roomstab.table_deleted"), false);
        fillTables(0);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

} // namespace rm
