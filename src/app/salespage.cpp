#include "salespage.h"

#include "clock.h"
#include "currencies.h"
#include "decimal.h"
#include "error.h"
#include "ingredients.h"
#include "menu.h"
#include "sales.h"
#include "services.h"
#include "stock.h"
#include "uihelpers.h"

#include <QBrush>
#include <QCalendarWidget>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>
#include <QTextCharFormat>
#include <QVBoxLayout>

namespace rm {

namespace {

enum Column { ColDish, ColPrice, ColQuantity, ColRevenue, ColNotes, ColCount };
const int RoleDish = Qt::UserRole;

const QColor kEntered(200, 235, 200);
const QColor kMissing(255, 214, 170);
const QColor kInvalid(255, 200, 200);

QTableWidgetItem *readOnly(const QString &text, bool number = false)
{
    QTableWidgetItem *item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    if (number)
        item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return item;
}

QString percent(qint64 basisPoints)
{
    return formatScaled(basisPoints, 2, 0) + QLatin1Char('%');
}

} // namespace

SalesPage::SalesPage(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
    , m_dirty(false)
    , m_loading(false)
    , m_closed(false)
    , m_entryWarning(false)
{
    setObjectName(QStringLiteral("salesPage"));
    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 12, 12, 12);
    outer->addWidget(ui::headingLabel(tr("Daily sales")));

    QHBoxLayout *body = new QHBoxLayout;
    QVBoxLayout *left = new QVBoxLayout;
    m_calendar = new QCalendarWidget;
    m_calendar->setObjectName(QStringLiteral("calendar"));
    m_calendar->setGridVisible(true);
    m_calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    m_calendar->setFirstDayOfWeek(Qt::Monday);
    m_calendar->setMaximumDate(localToday(services.clock()));
    left->addWidget(m_calendar);
    QLabel *legend = ui::plainLabel(tr("Green: sales entered.\nOrange: no sales entered for a past day."));
    legend->setWordWrap(true);
    left->addWidget(legend);
    QPushButton *today = new QPushButton(tr("&Today"));
    today->setObjectName(QStringLiteral("today"));
    left->addWidget(today);
    left->addStretch(1);
    body->addLayout(left);

    QVBoxLayout *right = new QVBoxLayout;
    m_header = ui::headingLabel(QString());
    m_header->setObjectName(QStringLiteral("salesHeader"));
    right->addWidget(m_header);
    m_status = ui::plainLabel();
    m_status->setObjectName(QStringLiteral("status"));
    m_status->setWordWrap(true);
    right->addWidget(m_status);
    m_table = new QTableWidget(0, ColCount);
    m_table->setObjectName(QStringLiteral("salesTable"));
    m_table->setHorizontalHeaderLabels(QStringList() << tr("Dish") << tr("Price") << tr("Quantity sold")
                                                     << tr("Revenue") << tr("Notes"));
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::AllEditTriggers);
    right->addWidget(m_table, 1);

    QFormLayout *other = new QFormLayout;
    m_otherAmount = new QLineEdit;
    m_otherAmount->setObjectName(QStringLiteral("otherAmount"));
    m_otherAmount->setMaximumWidth(140);
    m_otherNote = new QLineEdit;
    m_otherNote->setObjectName(QStringLiteral("otherNote"));
    m_otherNote->setMaxLength(500);
    m_otherNote->setPlaceholderText(tr("What it was, such as a room hire or a catering order"));
    QHBoxLayout *otherRow = new QHBoxLayout;
    otherRow->addWidget(m_otherAmount);
    otherRow->addWidget(m_otherNote, 1);
    other->addRow(tr("&Other revenue:"), otherRow);
    right->addLayout(other);

    m_totals = ui::plainLabel();
    m_totals->setObjectName(QStringLiteral("totals"));
    QFont bold = m_totals->font();
    bold.setBold(true);
    m_totals->setFont(bold);
    right->addWidget(m_totals);
    m_message = ui::messageLabel();
    m_message->setObjectName(QStringLiteral("message"));
    right->addWidget(m_message);

    QHBoxLayout *buttons = new QHBoxLayout;
    m_save = new QPushButton(tr("&Save day"));
    m_save->setObjectName(QStringLiteral("saveSales"));
    m_revert = new QPushButton(tr("&Undo changes"));
    m_revert->setObjectName(QStringLiteral("revert"));
    buttons->addStretch(1);
    buttons->addWidget(m_revert);
    buttons->addWidget(m_save);
    right->addLayout(buttons);
    body->addLayout(right, 1);
    outer->addLayout(body, 1);

    connect(m_calendar, &QCalendarWidget::selectionChanged, this, &SalesPage::calendarChanged);
    connect(m_calendar, &QCalendarWidget::currentPageChanged, this, &SalesPage::markCalendar);
    connect(today, &QPushButton::clicked, this, [this]() { goToDate(localToday(m_services.clock())); });
    connect(m_table, &QTableWidget::itemChanged, this, &SalesPage::itemChanged);
    connect(m_otherAmount, &QLineEdit::textEdited, this, &SalesPage::otherChanged);
    connect(m_otherNote, &QLineEdit::textEdited, this, &SalesPage::otherChanged);
    connect(m_save, &QPushButton::clicked, this, &SalesPage::save);
    connect(m_revert, &QPushButton::clicked, this, &SalesPage::revert);

    load(localToday(services.clock()));
    markCalendar();
}

void SalesPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refresh();
}

void SalesPage::refresh()
{
    m_calendar->setMaximumDate(localToday(m_services.clock()));
    // Unsaved changes are kept: the manager may have looked at another page in the middle of entering a day.
    if (!m_dirty)
        load(m_date.isValid() ? m_date : localToday(m_services.clock()));
    markCalendar();
}

bool SalesPage::goToDate(const QDate &date)
{
    if (!date.isValid())
        return false;
    if (date == m_date) {
        m_calendar->setSelectedDate(date);
        return true;
    }
    if (m_dirty
        && !ui::confirm(this, tr("The sales for %1 have changes that aren't saved. Leave them without saving?")
                                  .arg(toDateText(m_date)))) {
        m_calendar->blockSignals(true);
        m_calendar->setSelectedDate(m_date);
        m_calendar->blockSignals(false);
        return false;
    }
    load(date);
    return true;
}

void SalesPage::calendarChanged()
{
    goToDate(m_calendar->selectedDate());
}

void SalesPage::markCalendar()
{
    m_calendar->setDateTextFormat(QDate(), QTextCharFormat());
    const QDate first(m_calendar->yearShown(), m_calendar->monthShown(), 1);
    const QDate from = first.addDays(-7);
    const QDate to = first.addMonths(1).addDays(14);
    try {
        QTextCharFormat entered;
        entered.setBackground(kEntered);
        entered.setFontWeight(QFont::Bold);
        QTextCharFormat missing;
        missing.setBackground(kMissing);
        for (const QDate &d : m_services.sales().daysWithSales(from, to))
            m_calendar->setDateTextFormat(d, entered);
        // Gaps count from the first day with sales up to yesterday: today isn't over yet.
        const QDate start = m_services.sales().firstSalesDate();
        const QDate yesterday = localToday(m_services.clock()).addDays(-1);
        if (start.isValid()) {
            const QDate gapFrom = qMax(from, start);
            const QDate gapTo = qMin(to, yesterday);
            if (gapFrom <= gapTo) {
                for (const QDate &d : m_services.sales().daysWithoutSales(gapFrom, gapTo))
                    m_calendar->setDateTextFormat(d, missing);
            }
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void SalesPage::load(const QDate &date)
{
    m_loading = true;
    m_date = date;
    m_calendar->blockSignals(true);
    m_calendar->setSelectedDate(date);
    m_calendar->blockSignals(false);
    m_table->setRowCount(0);
    ui::setMessage(m_message, QString());
    m_entryWarning = false;
    m_header->setText(tr("Sales for %1").arg(QLocale(QLocale::English).toString(date, QStringLiteral("dddd d MMMM yyyy"))));
    try {
        const Currency home = m_services.currencies().home();
        const SalesDay day = m_services.sales().sheet(date);
        const QDate closed = m_services.stock().closedThrough();
        m_closed = closed.isValid() && date <= closed;

        // Grouped by category, in menu order; dishes no longer on the menu come under their old category.
        QStringList categories;
        for (const SalesLine &line : day.lines) {
            if (!categories.contains(line.categoryName))
                categories << line.categoryName;
        }
        QFont bold = m_table->font();
        bold.setBold(true);
        for (const QString &category : categories) {
            const int headerRow = m_table->rowCount();
            m_table->insertRow(headerRow);
            QTableWidgetItem *header = readOnly(category);
            header->setFont(bold);
            header->setFlags(Qt::ItemIsEnabled);
            m_table->setItem(headerRow, ColDish, header);
            m_table->setSpan(headerRow, ColDish, 1, ColCount);
            for (const SalesLine &line : day.lines) {
                if (line.categoryName != category)
                    continue;
                const int row = m_table->rowCount();
                m_table->insertRow(row);
                QTableWidgetItem *name = readOnly(line.dishName);
                name->setData(RoleDish, line.dishId);
                m_table->setItem(row, ColDish, name);
                QTableWidgetItem *price = new QTableWidgetItem(formatAmount(line.unitPrice, home));
                price->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
                QTableWidgetItem *quantity =
                    new QTableWidgetItem(line.id != 0 && line.quantity != 0 ? QString::number(line.quantity) : QString());
                quantity->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
                if (m_closed) {
                    price->setFlags(price->flags() & ~Qt::ItemIsEditable);
                    quantity->setFlags(quantity->flags() & ~Qt::ItemIsEditable);
                }
                m_table->setItem(row, ColPrice, price);
                m_table->setItem(row, ColQuantity, quantity);
                m_table->setItem(row, ColRevenue, readOnly(QString(), true));
                QStringList notes;
                if (!line.hasRecipe)
                    notes << tr("No recipe: uses no stock");
                else if (line.id != 0 && !line.costComplete)
                    notes << tr("Some ingredients have no cost");
                m_table->setItem(row, ColNotes, readOnly(notes.join(QStringLiteral("; "))));
            }
        }
        m_otherAmount->setText(day.otherRevenue != 0 ? formatAmount(day.otherRevenue, home) : QString());
        m_otherNote->setText(day.otherNote);
        m_otherAmount->setReadOnly(m_closed);
        m_otherNote->setReadOnly(m_closed);

        QString status;
        if (m_closed)
            status = tr("A stock count posted for %1 closes this day, so its sales can't be changed.")
                         .arg(toDateText(closed));
        else if (day.saved)
            status = tr("Saved. Changing a quantity puts back the stock it used and takes it out again with the "
                        "current recipe.");
        else
            status = tr("Not entered yet. Type the quantity sold of each dish; leave it empty for none.");
        if (day.saved && day.dishRevenue() > 0)
            status += QLatin1Char(' ')
                + tr("Food cost from recipes: %1 (%2 of dish sales).")
                      .arg(ui::money(home, day.cost()), percent(mulDiv(day.cost(), 10000, day.dishRevenue())));
        if (day.lines.isEmpty())
            status = tr("There are no active dishes. Add them on the Recipes & menu page.");
        m_status->setText(status);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_save->setEnabled(!m_closed);
    m_table->resizeColumnsToContents();
    m_loading = false;
    setDirty(false);
    updateTotals();
}

void SalesPage::setDirty(bool dirty)
{
    m_dirty = dirty;
    m_revert->setEnabled(dirty);
}

void SalesPage::itemChanged(QTableWidgetItem *item)
{
    if (m_loading)
        return;
    if (item->column() == ColPrice || item->column() == ColQuantity) {
        setDirty(true);
        updateTotals();
    }
}

void SalesPage::otherChanged()
{
    if (m_loading)
        return;
    setDirty(true);
    updateTotals();
}

void SalesPage::updateTotals()
{
    const bool wasLoading = m_loading;
    m_loading = true;
    try {
        const Currency home = m_services.currencies().home();
        qint64 portions = 0, revenue = 0, other = 0;
        int invalid = 0;
        for (int row = 0; row < m_table->rowCount(); ++row) {
            QTableWidgetItem *name = m_table->item(row, ColDish);
            if (!name || !name->data(RoleDish).isValid())
                continue;
            QTableWidgetItem *priceItem = m_table->item(row, ColPrice);
            QTableWidgetItem *quantityItem = m_table->item(row, ColQuantity);
            qint64 price = 0, quantity = 0;
            const bool priceOk = parseMoney(priceItem->text(), home, &price) && price >= 0;
            const QString quantityText = quantityItem->text().trimmed();
            const bool quantityOk = quantityText.isEmpty() || (parseScaled(quantityText, 0, &quantity) && quantity >= 0);
            priceItem->setBackground(priceOk ? QBrush() : QBrush(kInvalid));
            quantityItem->setBackground(quantityOk ? QBrush() : QBrush(kInvalid));
            QString revenueText;
            if (priceOk && quantityOk) {
                const qint64 lineRevenue = checkedMul(quantity, price);
                revenue = checkedAdd(revenue, lineRevenue);
                portions += quantity;
                if (quantity > 0)
                    revenueText = ui::money(home, lineRevenue);
            } else {
                ++invalid;
            }
            m_table->item(row, ColRevenue)->setText(revenueText);
        }
        const bool otherOk = m_otherAmount->text().trimmed().isEmpty() || parseMoney(m_otherAmount->text(), home, &other);
        if (!otherOk)
            ++invalid;
        m_totals->setText(tr("Portions: %1 | Dishes: %2 | Other: %3 | Total: %4")
                              .arg(portions)
                              .arg(ui::money(home, revenue), ui::money(home, other),
                                   ui::money(home, checkedAdd(revenue, other))));
        if (invalid > 0) {
            ui::setMessage(m_message, tr("Check the highlighted entries: a quantity is a whole number of portions, and a "
                                         "price is an amount such as 120."));
            m_entryWarning = true;
        } else if (m_entryWarning) {
            ui::setMessage(m_message, QString());
            m_entryWarning = false;
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_loading = wasLoading;
}

bool SalesPage::save()
{
    if (m_closed)
        return false;
    SalesDayInput input;
    input.date = m_date;
    try {
        const Currency home = m_services.currencies().home();
        for (int row = 0; row < m_table->rowCount(); ++row) {
            QTableWidgetItem *name = m_table->item(row, ColDish);
            if (!name || !name->data(RoleDish).isValid())
                continue;
            SalesLineInput line;
            line.dishId = name->data(RoleDish).toLongLong();
            if (!parseMoney(m_table->item(row, ColPrice)->text(), home, &line.unitPrice) || line.unitPrice < 0) {
                ui::setMessage(m_message, tr("Enter the price of %1 as an amount, such as 120.").arg(name->text()));
                m_entryWarning = true;
                m_table->setCurrentCell(row, ColPrice);
                return false;
            }
            const QString quantity = m_table->item(row, ColQuantity)->text().trimmed();
            if (!quantity.isEmpty() && (!parseScaled(quantity, 0, &line.quantity) || line.quantity < 0)) {
                ui::setMessage(m_message, tr("Enter the quantity of %1 as a whole number of portions.").arg(name->text()));
                m_entryWarning = true;
                m_table->setCurrentCell(row, ColQuantity);
                return false;
            }
            input.lines << line;
        }
        if (!m_otherAmount->text().trimmed().isEmpty() && !parseMoney(m_otherAmount->text(), home, &input.otherRevenue)) {
            ui::setMessage(m_message, tr("Enter the other revenue as an amount, such as 500."));
            m_entryWarning = true;
            return false;
        }
        input.otherNote = m_otherNote->text();

        ui::BusyCursor busy;
        m_services.sales().save(input);

        // FR-I7: stock taken below zero is flagged, never blocked.
        QSet<qint64> used;
        for (const SalesLineInput &line : input.lines) {
            if (line.quantity <= 0)
                continue;
            const QMap<qint64, qint64> ingredients =
                m_services.menu().ingredientsUsed(m_services.menu().dish(line.dishId), 1);
            for (auto it = ingredients.constBegin(); it != ingredients.constEnd(); ++it)
                used.insert(it.key());
        }
        QStringList belowZero;
        for (qint64 id : used) {
            const Ingredient ingredient = m_services.ingredients().get(id);
            if (ingredient.onHand < 0)
                belowZero << ingredient.name;
        }
        belowZero.sort(Qt::CaseInsensitive);
        load(m_date);
        markCalendar();
        if (belowZero.isEmpty())
            ui::setMessage(m_message, tr("Saved. The stock the recipes use has been taken out."), false);
        else
            ui::setMessage(m_message, tr("Saved. Stock is now below zero for: %1. A delivery or a count may be missing.")
                                          .arg(belowZero.join(QStringLiteral(", "))));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return false;
    }
    return true;
}

void SalesPage::revert()
{
    load(m_date);
}

int SalesPage::rowOf(qint64 dishId) const
{
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem *name = m_table->item(row, ColDish);
        if (name && name->data(RoleDish).isValid() && name->data(RoleDish).toLongLong() == dishId)
            return row;
    }
    return -1;
}

bool SalesPage::setQuantity(qint64 dishId, const QString &text)
{
    const int row = rowOf(dishId);
    if (row < 0 || !(m_table->item(row, ColQuantity)->flags() & Qt::ItemIsEditable))
        return false;
    m_table->item(row, ColQuantity)->setText(text);
    return true;
}

bool SalesPage::setPrice(qint64 dishId, const QString &text)
{
    const int row = rowOf(dishId);
    if (row < 0 || !(m_table->item(row, ColPrice)->flags() & Qt::ItemIsEditable))
        return false;
    m_table->item(row, ColPrice)->setText(text);
    return true;
}

void SalesPage::setOtherRevenue(const QString &amount, const QString &note)
{
    m_otherAmount->setText(amount);
    m_otherNote->setText(note);
    otherChanged();
}

QString SalesPage::totalsText() const
{
    return m_totals->text();
}

QString SalesPage::messageText() const
{
    return m_message->text();
}

} // namespace rm
