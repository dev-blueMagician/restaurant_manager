#include "salespage.h"
#include "texts.h"

#include "bills.h"
#include "billstab.h"
#include "clock.h"
#include "currencies.h"
#include "currencyui.h"
#include "decimal.h"
#include "error.h"
#include "sales.h"
#include "services.h"
#include "stock.h"
#include "theme.h"
#include "uihelpers.h"

#include <QCalendarWidget>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMap>
#include <QMetaObject>
#include <QPushButton>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTableView>
#include <QTableWidget>
#include <QTextCharFormat>
#include <QToolButton>
#include <QVBoxLayout>

namespace rm {

namespace {

enum Column { ColDish, ColQuantity, ColRevenue, ColNotes, ColCount };

const QColor kEntered(200, 235, 200);
const QColor kMissing(255, 214, 170);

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

// --- DaySummaryTab ---

DaySummaryTab::DaySummaryTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("daySummaryTab"));
    QHBoxLayout *body = new QHBoxLayout(this);
    QVBoxLayout *left = new QVBoxLayout;
    m_calendar = new QCalendarWidget;
    m_calendar->setObjectName(QStringLiteral("calendar"));
    m_calendar->setGridVisible(true);
    m_calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    m_calendar->setFirstDayOfWeek(Qt::Monday);
    m_calendar->setMaximumDate(localToday(services.clock()));
    m_calendar->setMinimumWidth(330);
    if (QToolButton *previous = m_calendar->findChild<QToolButton *>(QStringLiteral("qt_calendar_prevmonth")))
        previous->setIcon(ui::themeIcon(QStringLiteral("chevron-left"), QStringLiteral("primaryText")));
    if (QToolButton *next = m_calendar->findChild<QToolButton *>(QStringLiteral("qt_calendar_nextmonth")))
        next->setIcon(ui::themeIcon(QStringLiteral("chevron-right"), QStringLiteral("primaryText")));
    left->addWidget(m_calendar);
    QLabel *legend = ui::hintLabel(T("salespage.green_sales_entered_orange_no"));
    legend->setWordWrap(true);
    left->addWidget(legend);
    QPushButton *today = new QPushButton(T("salespage.today"));
    today->setObjectName(QStringLiteral("today"));
    left->addWidget(today);
    left->addStretch(1);
    body->addLayout(left);

    QVBoxLayout *right = new QVBoxLayout;
    m_header = ui::titleLabel(QString());
    m_header->setObjectName(QStringLiteral("salesHeader"));
    right->addWidget(m_header);
    m_status = ui::plainLabel();
    m_status->setObjectName(QStringLiteral("status"));
    m_status->setWordWrap(true);
    right->addWidget(m_status);
    m_table = new QTableWidget(0, ColCount);
    m_table->setObjectName(QStringLiteral("salesTable"));
    m_table->setHorizontalHeaderLabels(QStringList() << T("salespage.dish") << T("salespage.quantity_sold")
                                                     << T("salespage.revenue") << T("salespage.notes"));
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    right->addWidget(m_table, 2);
    right->addWidget(ui::plainLabel(T("salespage.by_room")));
    m_rooms = ui::tableView();
    m_rooms->setObjectName(QStringLiteral("roomTotals"));
    m_roomsModel = new QStandardItemModel(0, 3, m_rooms);
    m_roomsModel->setHorizontalHeaderLabels(QStringList() << T("salespage.room") << T("salespage.bills")
                                                          << T("salespage.revenue"));
    m_rooms->setModel(m_roomsModel);
    ui::colorMoney(m_rooms, m_services.currencies());
    right->addWidget(m_rooms, 1);
    m_totals = ui::plainLabel();
    m_totals->setObjectName(QStringLiteral("totals"));
    m_totals->setFont(ui::themeFont(ui::FontStyle::Heading, ui::FontSize::Normal));
    m_totals->setWordWrap(true);
    right->addWidget(m_totals);
    m_message = ui::messageLabel();
    right->addWidget(m_message);
    body->addLayout(right, 1);

    connect(m_calendar, &QCalendarWidget::selectionChanged, this, [this]() { goToDate(m_calendar->selectedDate()); });
    connect(m_calendar, &QCalendarWidget::currentPageChanged, this, &DaySummaryTab::markCalendar);
    connect(today, &QPushButton::clicked, this, [this]() { goToDate(localToday(m_services.clock())); });

    load(localToday(services.clock()));
    markCalendar();
}

void DaySummaryTab::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refresh();
}

QString DaySummaryTab::totalsText() const
{
    return m_totals->text();
}

void DaySummaryTab::refresh()
{
    m_calendar->setMaximumDate(localToday(m_services.clock()));
    load(m_date.isValid() ? m_date : localToday(m_services.clock()));
    markCalendar();
}

void DaySummaryTab::goToDate(const QDate &date)
{
    if (date.isValid())
        load(date);
}

void DaySummaryTab::markCalendar()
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

void DaySummaryTab::load(const QDate &date)
{
    m_date = date;
    {
        const QSignalBlocker blocker(m_calendar);
        m_calendar->setSelectedDate(date);
    }
    m_table->setRowCount(0);
    m_roomsModel->removeRows(0, m_roomsModel->rowCount());
    ui::setMessage(m_message, QString());
    m_header->setText(T("salespage.sales_for").arg(QLocale(QLocale::English).toString(date, QStringLiteral("dddd d MMMM yyyy"))));
    try {
        CurrencyService &currencies = m_services.currencies();
        const SalesDay day = m_services.sales().day(date);
        // Amounts from bills were charged in both currencies; the sheet's only in the main one.
        auto revenue = [&](qint64 a, qint64 b, qint64 c) {
            return day.fromBills ? currencies.bothNative(a, b, c) : currencies.both(a, date);
        };

        QStringList categories;
        for (const SalesLine &line : day.lines) {
            if (!categories.contains(line.categoryName))
                categories << line.categoryName;
        }
        const QFont bold = ui::themeFont(ui::FontStyle::Heading, ui::FontSize::Normal);
        for (const QString &category : categories) {
            const int headerRow = m_table->rowCount();
            m_table->insertRow(headerRow);
            QTableWidgetItem *header = readOnly(category);
            header->setFont(bold);
            m_table->setItem(headerRow, ColDish, header);
            m_table->setSpan(headerRow, ColDish, 1, ColCount);
            for (const SalesLine &line : day.lines) {
                if (line.categoryName != category)
                    continue;
                const int row = m_table->rowCount();
                m_table->insertRow(row);
                m_table->setItem(row, ColDish, readOnly(line.dishName));
                m_table->setItem(row, ColQuantity, readOnly(QString::number(line.quantity), true));
                m_table->setItem(row, ColRevenue, readOnly(revenue(line.revenue, line.revenueB, line.revenueC), true));
                QStringList notes;
                if (!line.hasRecipe)
                    notes << T("salespage.no_recipe_uses_no_stock");
                else if (!line.costComplete)
                    notes << T("salespage.some_ingredients_have_no_cost");
                m_table->setItem(row, ColNotes, readOnly(notes.join(QStringLiteral("; "))));
            }
        }

        // Per room, from the bills.
        int billCount = 0;
        QMap<QString, QList<qint64>> rooms; // room name: bills, A, B, C
        QStringList roomOrder;
        for (const Bill &b : m_services.bills().bills(date)) {
            if (b.cancelled)
                continue;
            ++billCount;
            const QString room = b.roomName.isEmpty() ? T("salespage.no_room") : b.roomName;
            if (!rooms.contains(room)) {
                rooms.insert(room, QList<qint64>() << 0 << 0 << 0 << 0);
                roomOrder << room;
            }
            QList<qint64> &sums = rooms[room];
            sums[0] += 1;
            sums[1] = checkedAdd(sums[1], b.totalA);
            sums[2] = checkedAdd(sums[2], b.totalB);
            sums[3] = checkedAdd(sums[3], b.totalC);
        }
        for (const QString &room : roomOrder) {
            const QList<qint64> &sums = rooms[room];
            m_roomsModel->appendRow(QList<QStandardItem *>() << ui::cell(room) << ui::cell(QString::number(sums.at(0)), true)
                                                             << ui::cell(currencies.bothNative(sums.at(1), sums.at(2), sums.at(3)), true));
        }
        m_rooms->resizeColumnsToContents();

        QString status;
        if (!day.saved)
            status = T("salespage.no_sales_yet");
        else if (day.fromBills)
            status = T("salespage.from_bills", billCount);
        else
            status = T("salespage.from_sheet");
        const QDate closed = m_services.stock().closedThrough();
        if (closed.isValid() && date <= closed)
            status += QLatin1Char(' ') + T("salespage.stock_count_posted_for_closes").arg(toDateText(closed));
        if (day.saved && day.dishRevenue() > 0)
            status += QLatin1Char(' ')
                + T("salespage.food_cost_from_recipes_of")
                      .arg(currencies.both(day.cost(), date), percent(mulDiv(day.cost(), 10000, day.dishRevenue())));
        m_status->setText(status);
        m_totals->setText(T("salespage.summary_totals")
                              .arg(day.portions())
                              .arg(revenue(day.dishRevenue(), day.dishRevenueB(), day.dishRevenueC()),
                                   revenue(day.otherRevenue, day.otherRevenueB, day.otherRevenueC),
                                   revenue(day.total(), day.totalB(), day.totalC())));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
}

// --- SalesPage ---

SalesPage::SalesPage(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_summary(nullptr)
{
    setObjectName(QStringLiteral("salesPage"));
    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 12, 12, 12);
    outer->addWidget(ui::headingLabel(T("salespage.daily_sales")));
    m_tabs = new QTabWidget;
    m_tabs->setObjectName(QStringLiteral("salesTabs"));
    m_bills = new BillsTab(services);
    m_tabs->addTab(m_bills, T("salespage.bills_tab"));
    // FR-B5, FR-U4: the day summary is for admins and clerks allowed it; otherwise it isn't even built.
    if (services.account().may(QStringLiteral("day_summary"))) {
        m_summary = new DaySummaryTab(services);
        m_tabs->addTab(m_summary, T("salespage.day_summary_tab"));
    }
    outer->addWidget(m_tabs, 1);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int) {
        QMetaObject::invokeMethod(m_tabs->currentWidget(), "refresh");
    });
}

void SalesPage::refresh()
{
    QMetaObject::invokeMethod(m_tabs->currentWidget(), "refresh");
}

} // namespace rm
