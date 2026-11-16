#ifndef RM_STOCKCOUNT_H
#define RM_STOCKCOUNT_H

#include "units.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QList>
#include <QString>

namespace rm {

class AuditLog;
class Clock;
class Database;
class IngredientService;
class ListService;
class StockService;

enum class CountScope { All, Category, Location };

struct StockCount
{
    qint64 id = 0;
    QDate date;
    CountScope scope = CountScope::All;
    qint64 scopeId = 0; // the category or location
    QString scopeName;  // "All ingredients", or the category or location
    bool posted = false;
    QString note;
    QDateTime postedAt;
    int lines = 0;
    int counted = 0;
};

// One ingredient on a count. For a draft, expected is worked out now; for a posted count it is what it was.
struct CountLine
{
    qint64 ingredientId = 0;
    QString name;
    Unit unit;
    qint64 expected = 0;
    bool isCounted = false;
    qint64 counted = 0;
    qint64 difference = 0;      // counted - expected
    qint64 differenceValue = 0; // home minor units
};

// Stock counts (FR-I5). A count is taken as at the end of a business day. Posting it writes the differences as
// count movements and closes stock up to that day.
class StockCountService
{
    Q_DECLARE_TR_FUNCTIONS(StockCountService)

public:
    StockCountService(Database &db, AuditLog &audit, IngredientService &ingredients, ListService &lists,
                      StockService &stock, const Clock &clock);

    // A new draft with a line for every active ingredient in scope.
    qint64 create(const QDate &date, CountScope scope, qint64 scopeId, const QString &note);

    // Newest first.
    QList<StockCount> list() const;
    StockCount get(qint64 id) const;
    QList<CountLine> lines(qint64 countId) const;

    // Sets or clears (isCounted false) the counted quantity of one line of a draft.
    void setCounted(qint64 countId, qint64 ingredientId, bool isCounted, qint64 quantity);

    // Writes an adjustment for every counted line that differs from what was expected. Lines not counted are
    // left as they are. Returns the number of adjustments.
    int post(qint64 countId);

    // Only drafts can be deleted (section 10).
    void removeDraft(qint64 countId);

    static QString scopeText(CountScope scope);

private:
    StockCount requireDraft(qint64 countId) const;

    Database &m_db;
    AuditLog &m_audit;
    IngredientService &m_ingredients;
    ListService &m_lists;
    StockService &m_stock;
    const Clock &m_clock;
};

} // namespace rm

#endif
