#include "liststab.h"
#include "texts.h"

#include "error.h"
#include "lists.h"
#include "services.h"
#include "uihelpers.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace rm {

ListsTab::ListsTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("listsTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);

    QFormLayout *top = new QFormLayout;
    m_kind = new QComboBox;
    m_kind->setObjectName(QStringLiteral("listKind"));
    for (ListKind kind : { ListKind::IngredientCategory, ListKind::Location, ListKind::WasteReason,
                           ListKind::ExpenseCategory })
        m_kind->addItem(ListService::kindName(kind), int(kind));
    top->addRow(T("liststab.list"), m_kind);
    layout->addLayout(top);

    m_items = new QListWidget;
    m_items->setObjectName(QStringLiteral("items"));
    layout->addWidget(m_items, 1);

    QHBoxLayout *editRow = new QHBoxLayout;
    m_name = new QLineEdit;
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setMaxLength(60);
    QLabel *nameLabel = new QLabel(T("liststab.name"));
    nameLabel->setBuddy(m_name);
    QPushButton *addButton = new QPushButton(T("liststab.add"));
    addButton->setObjectName(QStringLiteral("add"));
    QPushButton *renameButton = new QPushButton(T("liststab.rename"));
    renameButton->setObjectName(QStringLiteral("rename"));
    m_toggle = new QPushButton(T("liststab.deactivate"));
    m_toggle->setObjectName(QStringLiteral("toggle"));
    QPushButton *deleteButton = new QPushButton(T("liststab.delete"));
    deleteButton->setObjectName(QStringLiteral("delete"));
    editRow->addWidget(nameLabel);
    editRow->addWidget(m_name, 1);
    editRow->addWidget(addButton);
    editRow->addWidget(renameButton);
    editRow->addWidget(m_toggle);
    editRow->addWidget(deleteButton);
    layout->addLayout(editRow);

    QLabel *note = ui::hintLabel(T("liststab.item_that_has_been_used"));
    note->setWordWrap(true);
    layout->addWidget(note);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_kind, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &ListsTab::refresh);
    connect(m_items, &QListWidget::currentRowChanged, this, &ListsTab::selectionChanged);
    connect(addButton, &QPushButton::clicked, this, &ListsTab::add);
    connect(m_name, &QLineEdit::returnPressed, this, &ListsTab::add);
    connect(renameButton, &QPushButton::clicked, this, &ListsTab::rename);
    connect(m_toggle, &QPushButton::clicked, this, &ListsTab::toggleActive);
    connect(deleteButton, &QPushButton::clicked, this, &ListsTab::remove);

    refresh();
}

qint64 ListsTab::selectedId() const
{
    QListWidgetItem *item = m_items->currentItem();
    return item ? item->data(Qt::UserRole).toLongLong() : 0;
}

void ListsTab::refresh()
{
    const qint64 keep = selectedId();
    m_items->clear();
    try {
        const ListKind kind = ListKind(m_kind->currentData().toInt());
        for (const ListItem &item : m_services.lists().items(kind, true)) {
            QListWidgetItem *row = new QListWidgetItem(item.active ? item.name : T("liststab.inactive").arg(item.name));
            row->setData(Qt::UserRole, item.id);
            row->setData(Qt::UserRole + 1, item.active);
            if (!item.active)
                row->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
            m_items->addItem(row);
            if (item.id == keep)
                m_items->setCurrentItem(row);
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    selectionChanged();
}

void ListsTab::selectionChanged()
{
    QListWidgetItem *item = m_items->currentItem();
    const bool active = !item || item->data(Qt::UserRole + 1).toBool();
    m_toggle->setText(active ? T("liststab.deactivate") : T("liststab.activate"));
    if (item) {
        try {
            m_name->setText(m_services.lists().item(selectedId()).name);
        } catch (const Error &) {
        }
    }
}

void ListsTab::add()
{
    try {
        const qint64 id = m_services.lists().add(ListKind(m_kind->currentData().toInt()), m_name->text());
        ui::setMessage(m_message, T("liststab.added"), false);
        refresh();
        for (int i = 0; i < m_items->count(); ++i) {
            if (m_items->item(i)->data(Qt::UserRole).toLongLong() == id)
                m_items->setCurrentRow(i);
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void ListsTab::rename()
{
    const qint64 id = selectedId();
    if (id == 0) {
        ui::setMessage(m_message, T("liststab.choose_item_to_rename"));
        return;
    }
    try {
        m_services.lists().rename(id, m_name->text());
        ui::setMessage(m_message, T("liststab.renamed"), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    refresh();
}

void ListsTab::toggleActive()
{
    const qint64 id = selectedId();
    if (id == 0)
        return;
    try {
        const ListItem item = m_services.lists().item(id);
        m_services.lists().setActive(id, !item.active);
        ui::setMessage(m_message, item.active ? T("liststab.deactivated") : T("liststab.activated"), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    refresh();
}

void ListsTab::remove()
{
    const qint64 id = selectedId();
    if (id == 0)
        return;
    try {
        const ListItem item = m_services.lists().item(id);
        if (m_services.lists().isUsed(id)) {
            ui::setMessage(m_message, T("liststab.has_been_used_so_it").arg(item.name));
            return;
        }
        if (!ui::confirm(this, T("liststab.delete_2").arg(item.name)))
            return;
        m_services.lists().remove(id);
        ui::setMessage(m_message, T("liststab.deleted"), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    refresh();
}

} // namespace rm
