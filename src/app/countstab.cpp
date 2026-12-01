#include "countstab.h"
#include "texts.h"

#include "clock.h"
#include "currencies.h"
#include "error.h"
#include "lists.h"
#include "sales.h"
#include "services.h"
#include "stock.h"
#include "stockcount.h"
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

namespace {

const int kCountedColumn = 3;

QString signedQuantity(qint64 quantity, const Unit &unit)
{
    return quantity > 0 ? QStringLiteral("+") + formatQuantity(quantity, unit) : formatQuantity(quantity, unit);
}

} // namespace

// --- NewCountDialog ---

NewCountDialog::NewCountDialog(Services &services, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_countId(0)
{
    ui::prepareDialog(this);
    setWindowTitle(T("countstab.new_stock_count"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_date = ui::dateEdit(localToday(services.clock()));
    m_date->setObjectName(QStringLiteral("date"));
    m_date->setMaximumDate(localToday(services.clock()));
    form->addRow(T("countstab.count_as_at_end_of"), m_date);
    m_scope = new QComboBox;
    m_scope->setObjectName(QStringLiteral("scope"));
    for (CountScope scope : { CountScope::All, CountScope::Category, CountScope::Location })
        m_scope->addItem(StockCountService::scopeText(scope), int(scope));
    form->addRow(T("countstab.count"), m_scope);
    m_scopeItem = new QComboBox;
    m_scopeItem->setObjectName(QStringLiteral("scopeItem"));
    form->addRow(T("countstab.which"), m_scopeItem);
    m_note = new QLineEdit;
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setMaxLength(500);
    form->addRow(T("countstab.note"), m_note);
    layout->addLayout(form);

    QLabel *help = ui::hintLabel(T("countstab.count_is_compared_with_what"));
    help->setWordWrap(true);
    layout->addWidget(help);
    m_salesWarning = ui::messageLabel();
    m_salesWarning->setObjectName(QStringLiteral("salesWarning"));
    layout->addWidget(m_salesWarning);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    QPushButton *create = buttons->addButton(T("countstab.start_count"), QDialogButtonBox::AcceptRole);
    create->setObjectName(QStringLiteral("create"));
    create->setDefault(true);
    buttons->addButton(QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &NewCountDialog::create);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(m_scope, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &NewCountDialog::scopeChanged);
    connect(m_date, &QDateEdit::dateChanged, this, &NewCountDialog::dateChanged);
    scopeChanged();
    dateChanged();
    resize(420, sizeHint().height());
}

void NewCountDialog::dateChanged()
{
    QString warning;
    try {
        if (!m_services.sales().hasSales(m_date->date()))
            warning = T("countstab.no_sales_have_been_entered")
                          .arg(toDateText(m_date->date()));
    } catch (const Error &) {
    }
    ui::setMessage(m_salesWarning, warning);
}

void NewCountDialog::scopeChanged()
{
    const CountScope scope = CountScope(m_scope->currentData().toInt());
    m_scopeItem->clear();
    m_scopeItem->setEnabled(scope != CountScope::All);
    if (scope == CountScope::All)
        return;
    const ListKind kind = scope == CountScope::Category ? ListKind::IngredientCategory : ListKind::Location;
    try {
        for (const ListItem &item : m_services.lists().items(kind))
            m_scopeItem->addItem(item.name, item.id);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void NewCountDialog::create()
{
    const CountScope scope = CountScope(m_scope->currentData().toInt());
    try {
        m_countId = m_services.counts().create(m_date->date(), scope,
                                               scope == CountScope::All ? 0 : m_scopeItem->currentData().toLongLong(),
                                               m_note->text());
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

// --- CountDialog ---

CountDialog::CountDialog(Services &services, qint64 countId, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_countId(countId)
    , m_loading(false)
{
    ui::prepareDialog(this);
    setWindowFlags(windowFlags() | Qt::WindowMaximizeButtonHint);
    QVBoxLayout *layout = new QVBoxLayout(this);
    m_header = ui::headingLabel(QString());
    layout->addWidget(m_header);
    m_salesWarning = ui::messageLabel();
    m_salesWarning->setObjectName(QStringLiteral("salesWarning"));
    layout->addWidget(m_salesWarning);
    QLabel *help = ui::hintLabel(T("countstab.type_each_counted_quantity_in"));
    help->setWordWrap(true);
    layout->addWidget(help);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("linesTable"));
    m_table->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("countstab.ingredient") << T("countstab.unit") << T("countstab.expected") << T("countstab.counted")
                                                     << T("countstab.difference") << T("countstab.value"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);

    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    layout->addWidget(m_summary);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    m_post = buttons->addButton(T("countstab.post_count"), QDialogButtonBox::ActionRole);
    m_post->setObjectName(QStringLiteral("post"));
    buttons->addButton(QDialogButtonBox::Close);
    connect(m_post, &QPushButton::clicked, this, &CountDialog::post);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    layout->addWidget(buttons);

    connect(m_model, &QStandardItemModel::itemChanged, this, &CountDialog::itemChanged);
    load();
    resize(820, 600);
}

void CountDialog::load()
{
    m_loading = true;
    m_model->removeRows(0, m_model->rowCount());
    try {
        const StockCount count = m_services.counts().get(m_countId);
        setWindowTitle(T("countstab.stock_count").arg(toDateText(count.date)));
        m_header->setText(T("countstab.stock_count_at_end_of")
                              .arg(toDateText(count.date), count.scopeName,
                                   count.posted ? T("countstab.posted") : QString()));
        m_table->setEditTriggers(count.posted ? QAbstractItemView::NoEditTriggers
                                              : QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed
                                                    | QAbstractItemView::AnyKeyPressed);
        for (const CountLine &line : m_services.counts().lines(m_countId)) {
            QStandardItem *countedItem = new QStandardItem;
            countedItem->setEditable(!count.posted);
            countedItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(line.name, false, line.ingredientId) << ui::cell(line.unit.symbol)
                               << ui::cell(QString(), true) << countedItem << ui::cell(QString(), true)
                               << ui::cell(QString(), true));
        }
        m_post->setEnabled(!count.posted);
        ui::setMessage(m_salesWarning,
                       !count.posted && !m_services.sales().hasSales(count.date)
                           ? T("countstab.no_sales_have_been_entered_2")
                                 .arg(toDateText(count.date))
                           : QString());
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_loading = false;
    updateFigures();
    m_table->resizeColumnsToContents();
}

void CountDialog::updateFigures()
{
    // Fills in the figures of every row without rebuilding the table, so it is safe while a cell is being edited.
    m_loading = true;
    try {
        const Currency home = m_services.currencies().home();
        int counted = 0, lines = 0;
        qint64 total = 0;
        for (const CountLine &line : m_services.counts().lines(m_countId)) {
            for (int row = 0; row < m_model->rowCount(); ++row) {
                if (m_model->item(row, 0)->data(Qt::UserRole).toLongLong() != line.ingredientId)
                    continue;
                m_model->item(row, 2)->setText(formatQuantity(line.expected, line.unit, false));
                m_model->item(row, kCountedColumn)
                    ->setText(line.isCounted ? formatQuantity(line.counted, line.unit, false) : QString());
                m_model->item(row, 4)->setText(line.isCounted ? signedQuantity(line.difference, line.unit) : QString());
                m_model->item(row, 5)->setText(line.isCounted ? m_services.currencies().both(line.differenceValue) : QString());
            }
            ++lines;
            if (line.isCounted) {
                ++counted;
                total += line.differenceValue;
            }
        }
        m_summary->setText(T("countstab.of_ingredients_counted_net_difference")
                               .arg(counted)
                               .arg(lines)
                               .arg(m_services.currencies().both(total)));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_loading = false;
}

void CountDialog::itemChanged(QStandardItem *item)
{
    if (m_loading || item->column() != kCountedColumn)
        return;
    const qint64 ingredientId = m_model->item(item->row(), 0)->data(Qt::UserRole).toLongLong();
    const QString text = item->text().trimmed();
    try {
        const Ingredient ingredient = m_services.ingredients().get(ingredientId);
        if (text.isEmpty()) {
            m_services.counts().setCounted(m_countId, ingredientId, false, 0);
            ui::setMessage(m_message, QString());
        } else {
            qint64 quantity = 0;
            if (parseQuantity(text, ingredient.baseUnit, ingredient.unit(), &quantity)) {
                m_services.counts().setCounted(m_countId, ingredientId, true, quantity);
                ui::setMessage(m_message, QString());
            } else {
                ui::setMessage(m_message, T("countstab.isn_t_quantity_of_type")
                                              .arg(text, ingredient.name, ingredient.unit().symbol));
            }
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    updateFigures(); // also puts back what was saved if the text wasn't a quantity
}

bool CountDialog::enterCounted(qint64 ingredientId, const QString &text)
{
    for (int row = 0; row < m_model->rowCount(); ++row) {
        if (m_model->item(row, 0)->data(Qt::UserRole).toLongLong() == ingredientId) {
            m_model->item(row, kCountedColumn)->setText(text);
            return true;
        }
    }
    return false;
}

void CountDialog::post()
{
    try {
        const StockCount count = m_services.counts().get(m_countId);
        QString question = T("countstab.post_count_for").arg(toDateText(count.date));
        if (count.counted < count.lines)
            question += QLatin1Char(' ')
                + T("countstab.of_ingredients_are_counted_others")
                      .arg(count.counted)
                      .arg(count.lines);
        if (!m_services.sales().hasSales(count.date))
            question += QStringLiteral("\n\n") + T("countstab.no_sales_have_been_entered_3").arg(toDateText(count.date));
        question += QStringLiteral("\n\n")
            + T("countstab.posting_closes_stock_up_to")
                  .arg(toDateText(count.date));
        if (!ui::confirm(this, question))
            return;
        const int adjustments = m_services.counts().post(m_countId);
        ui::setMessage(m_message, T("countstab.posted_with_adjustments").arg(adjustments), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    load();
}

// --- CountsTab ---

CountsTab::CountsTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("countsTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    m_closed = ui::plainLabel();
    m_closed->setObjectName(QStringLiteral("closedThrough"));
    layout->addWidget(m_closed);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("countsTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("countstab.date") << T("countstab.counting") << T("countstab.status") << T("countstab.counted")
                                                     << T("countstab.note_2"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);

    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(T("countstab.new_count"));
    add->setObjectName(QStringLiteral("newCount"));
    m_open = new QPushButton(T("countstab.open"));
    m_open->setObjectName(QStringLiteral("openCount"));
    m_delete = new QPushButton(T("countstab.delete_draft"));
    m_delete->setObjectName(QStringLiteral("deleteCount"));
    buttons->addWidget(add);
    buttons->addWidget(m_open);
    buttons->addWidget(m_delete);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(add, &QPushButton::clicked, this, &CountsTab::newCount);
    connect(m_open, &QPushButton::clicked, this, &CountsTab::openCount);
    connect(m_table, &QTableView::activated, this, &CountsTab::openCount);
    connect(m_delete, &QPushButton::clicked, this, &CountsTab::deleteDraft);
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &CountsTab::updateButtons);
    refresh();
}

void CountsTab::refresh()
{
    const qint64 keep = ui::selectedId(m_table);
    m_model->removeRows(0, m_model->rowCount());
    try {
        const QDate closed = m_services.stock().closedThrough();
        m_closed->setText(closed.isValid() ? T("countstab.stock_is_closed_up_to").arg(toDateText(closed))
                                           : T("countstab.no_count_has_been_posted"));
        for (const StockCount &c : m_services.counts().list()) {
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(toDateText(c.date), false, c.id) << ui::cell(c.scopeName)
                               << ui::cell(c.posted ? T("countstab.posted_2") : T("countstab.draft"))
                               << ui::cell(T("countstab.of").arg(c.counted).arg(c.lines), true) << ui::cell(c.note));
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
    ui::selectId(m_table, keep);
    updateButtons();
}

void CountsTab::updateButtons()
{
    const qint64 id = ui::selectedId(m_table);
    m_open->setEnabled(id != 0);
    bool draft = false;
    if (id != 0) {
        try {
            draft = !m_services.counts().get(id).posted;
        } catch (const Error &) {
        }
    }
    m_delete->setEnabled(draft);
}

void CountsTab::newCount()
{
    NewCountDialog dialog(m_services, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    refresh();
    ui::selectId(m_table, dialog.countId());
    CountDialog sheet(m_services, dialog.countId(), this);
    sheet.exec();
    refresh();
}

void CountsTab::openCount()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    CountDialog sheet(m_services, id, this);
    sheet.exec();
    refresh();
}

void CountsTab::deleteDraft()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    if (!ui::confirm(this, T("countstab.delete_this_draft_count_and")))
        return;
    try {
        m_services.counts().removeDraft(id);
        ui::setMessage(m_message, T("countstab.draft_deleted"), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

} // namespace rm
