// Build step 2: currencies and rates (section 4), the editable lists (section 10), ingredients and the stock
// ledger (section 5).

#include "audit.h"
#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "error.h"
#include "ingredients.h"
#include "lists.h"
#include "menu.h"
#include "sales.h"
#include "services.h"
#include "stock.h"
#include "stockcount.h"
#include "testsupport.h"

#include <QScopedPointer>
#include <QTemporaryDir>
#include <QtTest>

using namespace rm;
using namespace rm::test;

namespace {

const qint64 kKg = 1000000;  // thousandths of a gram in a kilogram
const qint64 kPiece = 1000;  // thousandths of a piece

qint64 rate(const char *text)
{
    qint64 value = 0;
    parseRate(QString::fromLatin1(text), &value);
    return value;
}

} // namespace

class TestStock : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    // Currencies and rates
    void addCurrency();
    void editCurrency();
    void exchangeRates();
    void homeCurrencyFixedOnceMoneyRecorded();

    // Lists
    void defaultLists();
    void editLists();

    // Ingredients
    void createIngredient();
    void ingredientRules();
    void ingredientHistory();

    // Ledger
    void weightedAverageCost();
    void roundingAddsUp();
    void outgoingLimits();
    void belowZero();
    void reversals();
    void ledgerIsProtected();
    void movementHistory();
    void lowStock();

    // Counts
    void countDraft();
    void countPost();
    void countClosesStock();
    void countScopes();

private:
    Services &s() { return *m_services; }
    qint64 makeIngredient(const QString &name, BaseUnit base = BaseUnit::Gram, const QString &unit = QStringLiteral("kg"),
                          qint64 categoryId = 0);
    qint64 listId(ListKind kind, const QString &name);
    QDate today() const { return localToday(m_clock); }

    QScopedPointer<QTemporaryDir> m_dir;
    FakeClock m_clock;
    QScopedPointer<Services> m_services;
};

void TestStock::initTestCase()
{
    useFastPasswordHashing();
}

void TestStock::init()
{
    m_dir.reset(new QTemporaryDir);
    QVERIFY(m_dir->isValid());
    m_clock = FakeClock();
    m_services.reset(new Services(m_dir->path(), m_clock));
    AccountService::NewAccount account;
    account.restaurantName = QStringLiteral("Golden Dragon");
    account.homeCurrency = commonCurrencies().first(); // TWD, no decimals
    account.username = QStringLiteral("manager");
    account.password = QStringLiteral("dumplings 42");
    account.passwordAgain = account.password;
    s().account().createAccount(account);
}

void TestStock::cleanup()
{
    m_services.reset();
    m_dir.reset();
}

qint64 TestStock::makeIngredient(const QString &name, BaseUnit base, const QString &unit, qint64 categoryId)
{
    Ingredient i;
    i.name = name;
    i.baseUnit = base;
    i.displayUnit = unit;
    i.categoryId = categoryId;
    return s().ingredients().create(i);
}

qint64 TestStock::listId(ListKind kind, const QString &name)
{
    for (const ListItem &item : s().lists().items(kind, true)) {
        if (item.name == name)
            return item.id;
    }
    return 0;
}

// --- Currencies and rates ---

void TestStock::addCurrency()
{
    s().currencies().add(Currency(QStringLiteral("usd"), QStringLiteral("US dollar"), QStringLiteral("$"), 2));
    QVERIFY_EXCEPTION_THROWN(
        s().currencies().add(Currency(QStringLiteral("USD"), QStringLiteral("Again"), QStringLiteral("$"), 2)), Error);
    QVERIFY_EXCEPTION_THROWN(
        s().currencies().add(Currency(QStringLiteral("TWD"), QStringLiteral("Again"), QStringLiteral("$"), 0)), Error);
    QVERIFY_EXCEPTION_THROWN(
        s().currencies().add(Currency(QStringLiteral("EU"), QStringLiteral("Euro"), QStringLiteral("E"), 2)), Error);

    const QList<CurrencyInfo> list = s().currencies().list();
    QCOMPARE(list.size(), 2);
    QCOMPARE(list.at(0).currency.code, QStringLiteral("TWD"));
    QVERIFY(list.at(0).home);
    QCOMPARE(list.at(1).currency.code, QStringLiteral("USD"));
    QVERIFY(!list.at(1).hasRate);
    QCOMPARE(s().audit().recent(1).at(0).action, QString::fromLatin1(audit::CurrencyAdded));
}

void TestStock::editCurrency()
{
    s().currencies().add(Currency(QStringLiteral("USD"), QStringLiteral("US dollar"), QStringLiteral("$"), 2));
    s().currencies().update(QStringLiteral("USD"),
                            Currency(QStringLiteral("USD"), QStringLiteral("United States dollar"), QStringLiteral("US$"), 2));
    QCOMPARE(s().currencies().find(QStringLiteral("USD")).symbol, QStringLiteral("US$"));
    // A currency's code never changes.
    QVERIFY_EXCEPTION_THROWN(s().currencies().update(QStringLiteral("USD"), Currency(QStringLiteral("USX"),
                                                     QStringLiteral("x"), QStringLiteral("$"), 2)),
                             Error);

    s().currencies().setActive(QStringLiteral("USD"), false);
    QCOMPARE(s().currencies().list(false).size(), 1);
    s().currencies().setActive(QStringLiteral("USD"), true);
    QCOMPARE(s().currencies().list(false).size(), 2);
    QVERIFY_EXCEPTION_THROWN(s().currencies().setActive(QStringLiteral("TWD"), false), Error);
}

void TestStock::exchangeRates()
{
    CurrencyService &c = s().currencies();
    c.add(Currency(QStringLiteral("USD"), QStringLiteral("US dollar"), QStringLiteral("$"), 2));
    const QDate d1(2026, 11, 1), d2(2026, 11, 10);
    c.saveRate(QStringLiteral("USD"), d1, rate("32.1"));
    c.saveRate(QStringLiteral("USD"), d2, rate("32.45"));
    c.saveRate(QStringLiteral("USD"), d2, rate("32.5")); // same day: replaces
    QCOMPARE(c.rates(QStringLiteral("USD")).size(), 2);
    QCOMPARE(c.rates(QStringLiteral("USD")).first().rate, rate("32.5"));

    ExchangeRate found;
    QVERIFY(!c.rateOn(QStringLiteral("USD"), QDate(2026, 10, 31), &found)); // FR-C6: nothing before the first
    QVERIFY(c.rateOn(QStringLiteral("USD"), QDate(2026, 11, 5), &found));    // FR-C4: latest on or before
    QCOMPARE(found.rate, rate("32.1"));
    QCOMPARE(found.date, d1);
    QVERIFY(c.rateOn(QStringLiteral("USD"), QDate(2026, 12, 1), &found));
    QCOMPARE(found.rate, rate("32.5"));
    QCOMPARE(c.describeRate(QStringLiteral("USD"), found.rate), QStringLiteral("1 US dollar = 32.5 New Taiwan dollar"));
    QCOMPARE(c.list().at(1).latestRate.rate, rate("32.5"));

    c.deleteRate(found.id);
    QVERIFY(c.rateOn(QStringLiteral("USD"), QDate(2026, 12, 1), &found));
    QCOMPARE(found.rate, rate("32.1"));

    QVERIFY_EXCEPTION_THROWN(c.saveRate(QStringLiteral("TWD"), d1, rate("1")), Error); // no rate for home
    QVERIFY_EXCEPTION_THROWN(c.saveRate(QStringLiteral("XYZ"), d1, rate("1")), Error);
    QVERIFY_EXCEPTION_THROWN(c.saveRate(QStringLiteral("USD"), d1, 0), Error);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("INSERT INTO exchange_rates (currency, rate_date, "
                                                                    "rate, created_at) VALUES ('TWD', '2026-11-01', 1, 'x')")),
                             DatabaseError);
}

void TestStock::homeCurrencyFixedOnceMoneyRecorded()
{
    CurrencyService &c = s().currencies();
    // Before any money or rates, the home currency can still be corrected (FR-C1).
    QVERIFY(c.canChangeCodeAndDecimals(QStringLiteral("TWD")));
    c.update(QStringLiteral("TWD"), Currency(QStringLiteral("TWD"), QStringLiteral("New Taiwan dollar"),
                                             QStringLiteral("NT$"), 2));
    QCOMPARE(c.home().decimals, 2);
    c.update(QStringLiteral("TWD"), Currency(QStringLiteral("TWD"), QStringLiteral("New Taiwan dollar"),
                                             QStringLiteral("NT$"), 0));

    // An exchange rate is stated in the home currency, so it fixes the home currency too.
    c.add(Currency(QStringLiteral("USD"), QStringLiteral("US dollar"), QStringLiteral("$"), 2));
    c.saveRate(QStringLiteral("USD"), today(), rate("32"));
    QVERIFY(!c.canChangeCodeAndDecimals(QStringLiteral("TWD")));
    QVERIFY_EXCEPTION_THROWN(c.update(QStringLiteral("TWD"), Currency(QStringLiteral("TWD"),
                                      QStringLiteral("New Taiwan dollar"), QStringLiteral("NT$"), 2)),
                             Error);
    c.deleteRate(c.rates(QStringLiteral("USD")).first().id);
    QVERIFY(c.canChangeCodeAndDecimals(QStringLiteral("TWD")));

    // Stock value is money in the home currency.
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    s().stock().addOpeningStock(rice, today(), 10 * kKg, 500, QString());
    QVERIFY(c.anyMoneyRecorded());
    QVERIFY(!c.canChangeCodeAndDecimals(QStringLiteral("TWD")));
    // Name and symbol can still change.
    c.update(QStringLiteral("TWD"), Currency(QStringLiteral("TWD"), QStringLiteral("Taiwan dollar"),
                                             QStringLiteral("NT$"), 0));
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("UPDATE currencies SET decimals = 2 WHERE code = 'TWD'")),
                             DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("UPDATE currencies SET is_home = 0")), DatabaseError);
}

// --- Lists ---

void TestStock::defaultLists()
{
    QCOMPARE(s().lists().items(ListKind::IngredientCategory).size(), 10);
    QCOMPARE(s().lists().items(ListKind::Location).size(), 4);
    QCOMPARE(s().lists().items(ListKind::WasteReason).size(), 5);
    QCOMPARE(s().lists().items(ListKind::ExpenseCategory).size(), 6);
    QVERIFY(listId(ListKind::WasteReason, QStringLiteral("Spoiled")) != 0);
    QVERIFY(listId(ListKind::Location, QStringLiteral("Freezer")) != 0);
}

void TestStock::editLists()
{
    ListService &lists = s().lists();
    const qint64 id = lists.add(ListKind::Location, QStringLiteral("  Walk-in   cooler "));
    QCOMPARE(lists.item(id).name, QStringLiteral("Walk-in cooler"));
    QVERIFY_EXCEPTION_THROWN(lists.add(ListKind::Location, QStringLiteral("FREEZER")), Error);
    QVERIFY_EXCEPTION_THROWN(lists.add(ListKind::Location, QStringLiteral("  ")), Error);
    lists.add(ListKind::IngredientCategory, QStringLiteral("Freezer")); // another list may have the same name
    lists.rename(id, QStringLiteral("Cold room"));
    QCOMPARE(lists.item(id).name, QStringLiteral("Cold room"));
    QVERIFY_EXCEPTION_THROWN(lists.rename(id, QStringLiteral("fridge")), Error);

    lists.setActive(id, false);
    QCOMPARE(lists.items(ListKind::Location).size(), 4);
    QCOMPARE(lists.items(ListKind::Location, true).size(), 5);
    QVERIFY_EXCEPTION_THROWN(lists.checkUsable(id, ListKind::Location), Error);
    lists.setActive(id, true);
    QVERIFY_EXCEPTION_THROWN(lists.checkUsable(id, ListKind::IngredientCategory), Error);

    // Unused items can be deleted; used ones only deactivated.
    QVERIFY(!lists.isUsed(id));
    Ingredient ice;
    ice.name = QStringLiteral("Ice");
    ice.locationId = id;
    s().ingredients().create(ice);
    QVERIFY(lists.isUsed(id));
    QVERIFY_EXCEPTION_THROWN(lists.remove(id), Error);
    const qint64 unused = lists.add(ListKind::WasteReason, QStringLiteral("Dropped"));
    lists.remove(unused);
    QVERIFY_EXCEPTION_THROWN(lists.item(unused), Error);
}

// --- Ingredients ---

void TestStock::createIngredient()
{
    const qint64 meat = listId(ListKind::IngredientCategory, QStringLiteral("Meat"));
    const qint64 fridge = listId(ListKind::Location, QStringLiteral("Fridge"));
    Ingredient i;
    i.name = QStringLiteral("  Chicken   thigh ");
    i.categoryId = meat;
    i.locationId = fridge;
    i.baseUnit = BaseUnit::Gram;
    i.displayUnit = QStringLiteral("KG");
    i.reorderLevel = 5 * kKg;
    i.reorderQuantity = 10 * kKg;
    i.notes = QStringLiteral("Boneless");
    const qint64 id = s().ingredients().create(i);

    const Ingredient got = s().ingredients().get(id);
    QCOMPARE(got.name, QStringLiteral("Chicken thigh"));
    QCOMPARE(got.displayUnit, QStringLiteral("kg"));
    QCOMPARE(got.categoryName, QStringLiteral("Meat"));
    QCOMPARE(got.locationName, QStringLiteral("Fridge"));
    QCOMPARE(got.onHand, qint64(0));
    QVERIFY(!got.hasCost());
    QCOMPARE(got.unit().exponent, 3);

    makeIngredient(QStringLiteral("Soy sauce"), BaseUnit::Millilitre, QStringLiteral("L"));
    IngredientFilter filter;
    filter.search = QStringLiteral("CHICK");
    QCOMPARE(s().ingredients().list(filter).size(), 1);
    filter = IngredientFilter();
    filter.categoryId = meat;
    QCOMPARE(s().ingredients().list(filter).size(), 1);
    QCOMPARE(s().ingredients().list().size(), 2);
    QCOMPARE(s().ingredients().list().first().name, QStringLiteral("Chicken thigh"));
    QCOMPARE(s().audit().recent(1).at(0).action, QString::fromLatin1(audit::IngredientAdded));
}

void TestStock::ingredientRules()
{
    makeIngredient(QStringLiteral("Rice"));
    QVERIFY_EXCEPTION_THROWN(makeIngredient(QStringLiteral("RICE")), Error);
    QVERIFY_EXCEPTION_THROWN(makeIngredient(QStringLiteral("  ")), Error);
    QVERIFY_EXCEPTION_THROWN(makeIngredient(QStringLiteral("Milk"), BaseUnit::Millilitre, QStringLiteral("kg")), Error);
    QVERIFY_EXCEPTION_THROWN(makeIngredient(QStringLiteral("Eggs"), BaseUnit::Piece, QStringLiteral("g")), Error);
    const qint64 location = listId(ListKind::Location, QStringLiteral("Bar"));
    QVERIFY_EXCEPTION_THROWN(makeIngredient(QStringLiteral("Lime"), BaseUnit::Piece, QStringLiteral("pcs"), location),
                             Error); // a location isn't a category

    // A deactivated ingredient is hidden from the list by default.
    const qint64 eggs = makeIngredient(QStringLiteral("Eggs"), BaseUnit::Piece, QStringLiteral("pcs"));
    s().ingredients().setActive(eggs, false);
    QCOMPARE(s().ingredients().list().size(), 1);
    IngredientFilter all;
    all.includeInactive = true;
    QCOMPARE(s().ingredients().list(all).size(), 2);
}

void TestStock::ingredientHistory()
{
    IngredientService &ingredients = s().ingredients();
    const qint64 flour = makeIngredient(QStringLiteral("Flour"));
    // With no history the base unit can change and the ingredient can be deleted.
    Ingredient i = ingredients.get(flour);
    i.baseUnit = BaseUnit::Millilitre;
    i.displayUnit = QStringLiteral("ml");
    ingredients.update(i);
    i.baseUnit = BaseUnit::Gram;
    i.displayUnit = QStringLiteral("g");
    ingredients.update(i);
    QVERIFY(!ingredients.hasHistory(flour));

    s().stock().addOpeningStock(flour, today(), 2 * kKg, 100, QString());
    QVERIFY(ingredients.hasHistory(flour));
    i = ingredients.get(flour);
    i.displayUnit = QStringLiteral("kg"); // the display unit can always change
    ingredients.update(i);
    i.baseUnit = BaseUnit::Piece;
    i.displayUnit = QStringLiteral("pcs");
    QVERIFY_EXCEPTION_THROWN(ingredients.update(i), Error);
    QVERIFY_EXCEPTION_THROWN(ingredients.remove(flour), Error);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("DELETE FROM ingredients WHERE id = %1").arg(flour)),
                             DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("UPDATE ingredients SET base_unit = 2, "
                                                                    "display_unit = 'pcs' WHERE id = %1").arg(flour)),
                             DatabaseError);

    const qint64 unused = makeIngredient(QStringLiteral("Saffron"));
    ingredients.remove(unused);
    QVERIFY_EXCEPTION_THROWN(ingredients.get(unused), Error);
}

// --- Ledger ---

void TestStock::weightedAverageCost()
{
    StockService &stock = s().stock();
    const qint64 pork = makeIngredient(QStringLiteral("Pork belly"));
    const qint64 spoiled = listId(ListKind::WasteReason, QStringLiteral("Spoiled"));

    stock.addOpeningStock(pork, today(), 10 * kKg, 1000, QStringLiteral("first stock"));
    Ingredient p = s().ingredients().get(pork);
    QCOMPARE(p.onHand, 10 * kKg);
    QCOMPARE(p.stockValue, qint64(1000));
    QCOMPARE(p.averageCostPerUnit(), qint64(100)); // per kg

    // Taking out 2.5 kg removes a quarter of the value.
    stock.takeOut(pork, today(), MovementKind::Waste, 2500000, spoiled, QStringLiteral("left out"));
    p = s().ingredients().get(pork);
    QCOMPARE(p.onHand, qint64(7500000));
    QCOMPARE(p.stockValue, qint64(750));

    // New stock at another cost changes the average: (750 + 1000) / 12.5 kg = 140 per kg.
    stock.addOpeningStock(pork, today(), 5 * kKg, 1000, QString());
    p = s().ingredients().get(pork);
    QCOMPARE(p.stockValue, qint64(1750));
    QCOMPARE(p.averageCostPerUnit(), qint64(140));

    // Taking all of it removes exactly the value left.
    stock.takeOut(pork, today(), MovementKind::KitchenUse, p.onHand, 0, QString());
    p = s().ingredients().get(pork);
    QCOMPARE(p.onHand, qint64(0));
    QCOMPARE(p.stockValue, qint64(0));
    // The last average cost is kept for stock that goes below zero later.
    QCOMPARE(p.averageCostPerUnit(), qint64(140));

    const QList<Movement> history = stock.movements(MovementFilter());
    QCOMPARE(history.size(), 4);
    QCOMPARE(history.first().kind, MovementKind::KitchenUse);
    QCOMPARE(history.first().value, qint64(-1750));
    QCOMPARE(history.last().note, QStringLiteral("first stock"));
    QCOMPARE(history.at(2).reasonName, QStringLiteral("Spoiled"));
}

void TestStock::roundingAddsUp()
{
    // 3 pieces worth 100 taken out one at a time: 33, 34 and 33. The ledger never loses or invents a cent.
    StockService &stock = s().stock();
    const qint64 lemons = makeIngredient(QStringLiteral("Lemons"), BaseUnit::Piece, QStringLiteral("pcs"));
    stock.addOpeningStock(lemons, today(), 3 * kPiece, 100, QString());
    QList<qint64> values;
    for (int i = 0; i < 3; ++i) {
        stock.takeOut(lemons, today(), MovementKind::StaffMeal, kPiece, 0, QString());
        values << -stock.movements(MovementFilter()).first().value;
    }
    QCOMPARE(values, QList<qint64>() << 33 << 34 << 33);
    QCOMPARE(s().ingredients().get(lemons).stockValue, qint64(0));
}

void TestStock::outgoingLimits()
{
    StockService &stock = s().stock();
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    stock.addOpeningStock(rice, today(), 1 * kKg, 50, QString());
    const qint64 spoiled = listId(ListKind::WasteReason, QStringLiteral("Spoiled"));

    // FR-I7: waste, staff meals and kitchen use can't take more than is on hand.
    QVERIFY_EXCEPTION_THROWN(stock.takeOut(rice, today(), MovementKind::Waste, 2 * kKg, spoiled, QString()), Error);
    QVERIFY_EXCEPTION_THROWN(stock.takeOut(rice, today(), MovementKind::StaffMeal, 1 * kKg + 1, 0, QString()), Error);
    QVERIFY_EXCEPTION_THROWN(stock.takeOut(rice, today(), MovementKind::Waste, 1000, 0, QString()), Error); // no reason
    QVERIFY_EXCEPTION_THROWN(stock.takeOut(rice, today(), MovementKind::Waste, 0, spoiled, QString()), Error);
    QVERIFY_EXCEPTION_THROWN(stock.takeOut(rice, today(), MovementKind::Sale, 1000, 0, QString()), Error);
    QVERIFY_EXCEPTION_THROWN(stock.takeOut(rice, today().addDays(1), MovementKind::StaffMeal, 1000, 0, QString()), Error);
    QVERIFY_EXCEPTION_THROWN(stock.addOpeningStock(rice, today(), 0, 0, QString()), Error);
    QVERIFY_EXCEPTION_THROWN(stock.addOpeningStock(rice, today(), 1000, -1, QString()), Error);

    // A deactivated waste reason can't be used, nor can a deactivated ingredient.
    s().lists().setActive(spoiled, false);
    QVERIFY_EXCEPTION_THROWN(stock.takeOut(rice, today(), MovementKind::Waste, 1000, spoiled, QString()), Error);
    s().ingredients().setActive(rice, false);
    QVERIFY_EXCEPTION_THROWN(stock.addOpeningStock(rice, today(), 1000, 0, QString()), Error);

    QCOMPARE(s().ingredients().get(rice).onHand, 1 * kKg);
}

void TestStock::belowZero()
{
    // Sales consumption may take stock below zero (FR-I7): 3 portions of a dish using 1 kg each, with 1 kg on hand.
    StockService &stock = s().stock();
    const qint64 noodles = makeIngredient(QStringLiteral("Noodles"));
    stock.addOpeningStock(noodles, today(), 1 * kKg, 80, QString());

    Ingredient n = s().ingredients().get(noodles);
    QCOMPARE(StockService::valueOut(n, 3 * kKg), qint64(240)); // all 80 on hand, then 2 kg more at 80 per kg
    Dish soup;
    soup.name = QStringLiteral("Noodle soup");
    soup.price = 100;
    RecipeLine line;
    line.componentId = noodles;
    line.quantity = 1 * kKg;
    soup.lines << line;
    SalesDayInput day;
    day.date = today();
    SalesLineInput sold;
    sold.dishId = s().menu().createDish(soup);
    sold.quantity = 3;
    sold.unitPrice = 100;
    day.lines << sold;
    s().sales().save(day);
    n = s().ingredients().get(noodles);
    QCOMPARE(n.onHand, -2 * kKg);
    QCOMPARE(n.stockValue, qint64(-160));
    QVERIFY(!n.isLow()); // no reorder level set

    // With nothing on hand, taking out more uses the last average cost.
    QCOMPARE(StockService::valueOut(n, 1 * kKg), qint64(80));
    // Stock coming back above zero sets a new average.
    stock.addOpeningStock(noodles, today(), 4 * kKg, 400, QString());
    n = s().ingredients().get(noodles);
    QCOMPARE(n.onHand, 2 * kKg);
    QCOMPARE(n.stockValue, qint64(240));
    QCOMPARE(n.averageCostPerUnit(), qint64(120));

    // An ingredient with no cost at all is valued at zero.
    Ingredient fresh;
    QCOMPARE(StockService::valueOut(fresh, 1 * kKg), qint64(0));
    QCOMPARE(StockService::valueIn(fresh, 1 * kKg), qint64(0));
}

void TestStock::reversals()
{
    StockService &stock = s().stock();
    const qint64 beef = makeIngredient(QStringLiteral("Beef"));
    const qint64 damaged = listId(ListKind::WasteReason, QStringLiteral("Damaged"));
    const qint64 opening = stock.addOpeningStock(beef, today(), 4 * kKg, 2000, QString());
    const qint64 waste = stock.takeOut(beef, today(), MovementKind::Waste, 1 * kKg, damaged, QString());

    QVERIFY(stock.canReverse(stock.movement(waste)));
    const qint64 reversal = stock.reverse(waste);
    const Movement r = stock.movement(reversal);
    QCOMPARE(r.kind, MovementKind::Waste);
    QCOMPARE(r.quantity, 1 * kKg);
    QCOMPARE(r.value, qint64(500));
    QCOMPARE(r.reversesId, waste);
    QCOMPARE(stock.movement(waste).reversedById, reversal);
    QCOMPARE(s().ingredients().get(beef).onHand, 4 * kKg);
    QCOMPARE(s().ingredients().get(beef).stockValue, qint64(2000));
    QCOMPARE(s().audit().recent(1).at(0).action, QString::fromLatin1(audit::MovementReversed));

    QVERIFY(!stock.canReverse(stock.movement(waste)));
    QVERIFY_EXCEPTION_THROWN(stock.reverse(waste), Error);    // only once
    QVERIFY_EXCEPTION_THROWN(stock.reverse(reversal), Error); // a reversal isn't reversed

    // Opening stock that has been partly used can't be reversed.
    stock.takeOut(beef, today(), MovementKind::StaffMeal, 1 * kKg, 0, QString());
    QVERIFY_EXCEPTION_THROWN(stock.reverse(opening), Error);

    // The database refuses a reversal that doesn't exactly undo its movement.
    NewMovement wrong;
    wrong.ingredientId = beef;
    wrong.date = today();
    wrong.kind = MovementKind::StaffMeal;
    wrong.quantity = 1 * kKg;
    wrong.value = 499;
    wrong.reversesId = stock.movements(MovementFilter()).first().id;
    QVERIFY_EXCEPTION_THROWN(stock.insertMovement(wrong), DatabaseError);
}

void TestStock::ledgerIsProtected()
{
    const qint64 salt = makeIngredient(QStringLiteral("Salt"));
    s().stock().addOpeningStock(salt, today(), 1 * kKg, 30, QString());
    Database &db = s().database();
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("UPDATE stock_movements SET quantity = 5")), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("DELETE FROM stock_movements")), DatabaseError);
    // On hand must always equal the ledger (NFR-4).
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("UPDATE stock_levels SET on_hand = on_hand + 1")), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("UPDATE stock_levels SET value = 0")), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("DELETE FROM stock_levels")), DatabaseError);
    // Movements must go the right way for their kind.
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("INSERT INTO stock_movements (ingredient_id, business_date, kind, "
                                                        "quantity, value, created_at) VALUES (%1, '2026-11-15', 'waste', "
                                                        "1000, 0, 'x')").arg(salt)),
                             DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("INSERT INTO stock_movements (ingredient_id, business_date, kind, "
                                                        "quantity, value, created_at) VALUES (%1, '2026-11-15', 'opening', "
                                                        "1000.5, 0, 'x')").arg(salt)),
                             DatabaseError);
    QCOMPARE(s().ingredients().get(salt).onHand, 1 * kKg);
}

void TestStock::movementHistory()
{
    StockService &stock = s().stock();
    const qint64 tea = makeIngredient(QStringLiteral("Tea, \"oolong\""), BaseUnit::Gram, QStringLiteral("g"));
    const qint64 milk = makeIngredient(QStringLiteral("Milk"), BaseUnit::Millilitre, QStringLiteral("L"));
    const QDate d1 = today().addDays(-10), d2 = today().addDays(-5), d3 = today();
    stock.addOpeningStock(tea, d1, 500000, 400, QString());
    stock.addOpeningStock(milk, d1, 12000000, 900, QString());
    stock.takeOut(tea, d2, MovementKind::StaffMeal, 20000, 0, QStringLiteral("=SUM(A1)"));
    stock.takeOut(milk, d3, MovementKind::KitchenUse, 1500000, 0, QString());

    MovementFilter filter;
    QCOMPARE(stock.movements(filter).size(), 4);
    filter.ingredientId = tea;
    QCOMPARE(stock.movements(filter).size(), 2);
    filter = MovementFilter();
    filter.from = d2;
    QCOMPARE(stock.movements(filter).size(), 2);
    filter.to = d2;
    QCOMPARE(stock.movements(filter).size(), 1);
    filter = MovementFilter();
    filter.kinds << MovementKind::Opening;
    QCOMPARE(stock.movements(filter).size(), 2);
    filter = MovementFilter();
    filter.limit = 3;
    QCOMPARE(stock.movements(filter).size(), 3);
    QCOMPARE(stock.movements(filter).first().date, d3); // newest first

    QCOMPARE(stock.onHandAt(milk, d1), 12000000LL);
    QCOMPARE(stock.onHandAt(milk, d3), 10500000LL);
    QCOMPARE(stock.onHandAt(milk, d1.addDays(-1)), 0LL);

    // CSV, oldest first, in display units, with text a spreadsheet would run made harmless.
    const QString csv = stock.movementsCsv(MovementFilter(), 0);
    const QStringList lines = csv.split(QStringLiteral("\r\n"), QString::SkipEmptyParts);
    QCOMPARE(lines.size(), 5);
    QCOMPARE(lines.at(0), QStringLiteral("date,ingredient,type,quantity,unit,value,reason,note,reversal_of,id"));
    QVERIFY(lines.at(1).startsWith(toDateText(d1) + QStringLiteral(",\"Tea, \"\"oolong\"\"\",Opening stock,500,g,400,")));
    QVERIFY(lines.at(3).contains(QStringLiteral(",Staff meal,-20,g,-16,,'=SUM(A1),")));
    QVERIFY(lines.at(4).contains(QStringLiteral(",Kitchen use,-1.5,L,")));
}

void TestStock::lowStock()
{
    IngredientService &ingredients = s().ingredients();
    Ingredient oil;
    oil.name = QStringLiteral("Oil");
    oil.baseUnit = BaseUnit::Millilitre;
    oil.displayUnit = QStringLiteral("L");
    oil.reorderLevel = 5000000; // 5 L
    const qint64 oilId = ingredients.create(oil);
    Ingredient sugar;
    sugar.name = QStringLiteral("Sugar");
    sugar.reorderLevel = 2 * kKg;
    sugar.reorderQuantity = 25 * kKg;
    const qint64 sugarId = ingredients.create(sugar);
    makeIngredient(QStringLiteral("Pepper")); // no reorder level: never low

    s().stock().addOpeningStock(oilId, today(), 3000000, 300, QString());
    s().stock().addOpeningStock(sugarId, today(), 2 * kKg, 60, QString());
    const QList<StockService::LowStock> low = s().stock().lowStock();
    QCOMPARE(low.size(), 2);
    QCOMPARE(low.at(0).ingredient.name, QStringLiteral("Oil"));
    QCOMPARE(low.at(0).suggested, qint64(7000000)); // up to twice the reorder level: 10 L - 3 L
    QCOMPARE(low.at(1).suggested, 25 * kKg);        // the reorder quantity
}

// --- Counts ---

void TestStock::countDraft()
{
    StockService &stock = s().stock();
    StockCountService &counts = s().counts();
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    const qint64 eggs = makeIngredient(QStringLiteral("Eggs"), BaseUnit::Piece, QStringLiteral("pcs"));
    const qint64 old = makeIngredient(QStringLiteral("Old item"));
    s().ingredients().setActive(old, false);
    stock.addOpeningStock(rice, today().addDays(-3), 10 * kKg, 500, QString());
    stock.addOpeningStock(eggs, today().addDays(-3), 60 * kPiece, 300, QString());

    const QDate countDate = today().addDays(-1);
    const qint64 id = counts.create(countDate, CountScope::All, 0, QStringLiteral("month end"));
    StockCount count = counts.get(id);
    QCOMPARE(count.lines, 2); // inactive ingredients aren't counted
    QCOMPARE(count.counted, 0);
    QVERIFY(!count.posted);

    counts.setCounted(id, rice, true, 9 * kKg);
    QList<CountLine> lines = counts.lines(id);
    QCOMPARE(lines.size(), 2);
    QCOMPARE(lines.at(1).name, QStringLiteral("Rice"));
    QCOMPARE(lines.at(1).expected, 10 * kKg);
    QCOMPARE(lines.at(1).difference, -1 * kKg);
    QCOMPARE(lines.at(1).differenceValue, qint64(-50));
    QVERIFY(!lines.at(0).isCounted);

    // A movement dated after the count doesn't change what was expected at the end of the count's day.
    stock.takeOut(rice, today(), MovementKind::StaffMeal, 1 * kKg, 0, QString());
    QCOMPARE(counts.lines(id).at(1).expected, 10 * kKg);

    counts.setCounted(id, rice, false, 0);
    QCOMPARE(counts.get(id).counted, 0);
    QVERIFY_EXCEPTION_THROWN(counts.setCounted(id, rice, true, -1), Error);
    QVERIFY_EXCEPTION_THROWN(counts.setCounted(id, old, true, 1), Error); // not on this count
    QVERIFY_EXCEPTION_THROWN(counts.create(today().addDays(1), CountScope::All, 0, QString()), Error); // future

    counts.removeDraft(id);
    QVERIFY(counts.list().isEmpty());
}

void TestStock::countPost()
{
    StockService &stock = s().stock();
    StockCountService &counts = s().counts();
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    const qint64 eggs = makeIngredient(QStringLiteral("Eggs"), BaseUnit::Piece, QStringLiteral("pcs"));
    const qint64 salt = makeIngredient(QStringLiteral("Salt"));
    stock.addOpeningStock(rice, today().addDays(-3), 10 * kKg, 500, QString());
    stock.addOpeningStock(eggs, today().addDays(-3), 60 * kPiece, 300, QString());
    stock.addOpeningStock(salt, today().addDays(-3), 1 * kKg, 20, QString());

    const QDate countDate = today().addDays(-1);
    const qint64 id = counts.create(countDate, CountScope::All, 0, QString());
    counts.setCounted(id, rice, true, 9500000); // 0.5 kg missing
    counts.setCounted(id, eggs, true, 62 * kPiece); // 2 found
    // Salt isn't counted, so it is left as it is.
    QCOMPARE(counts.post(id), 2);

    QCOMPARE(s().ingredients().get(rice).onHand, qint64(9500000));
    QCOMPARE(s().ingredients().get(rice).stockValue, qint64(475));
    QCOMPARE(s().ingredients().get(eggs).onHand, 62 * kPiece);
    QCOMPARE(s().ingredients().get(eggs).stockValue, qint64(310)); // the gain is valued at the average cost
    QCOMPARE(s().ingredients().get(salt).onHand, 1 * kKg);

    MovementFilter filter;
    filter.kinds << MovementKind::Count;
    const QList<Movement> adjustments = stock.movements(filter);
    QCOMPARE(adjustments.size(), 2);
    QCOMPARE(adjustments.first().date, countDate);
    QCOMPARE(adjustments.first().countId, id);

    const StockCount count = counts.get(id);
    QVERIFY(count.posted);
    QVERIFY(count.postedAt.isValid());
    const QList<CountLine> lines = counts.lines(id);
    QCOMPARE(lines.at(0).name, QStringLiteral("Eggs"));
    QCOMPARE(lines.at(0).expected, 60 * kPiece);
    QCOMPARE(lines.at(0).differenceValue, qint64(10));
    QCOMPARE(lines.at(1).differenceValue, qint64(-25));
    QCOMPARE(s().audit().recent(1).at(0).action, QString::fromLatin1(audit::CountPosted));

    // A posted count is kept as it is.
    QVERIFY_EXCEPTION_THROWN(counts.setCounted(id, rice, true, 1), Error);
    QVERIFY_EXCEPTION_THROWN(counts.removeDraft(id), Error);
    QVERIFY_EXCEPTION_THROWN(counts.post(id), Error);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("UPDATE stock_count_lines SET counted = 1")),
                             DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("DELETE FROM stock_counts")), DatabaseError);

    // A count with no differences writes nothing, but still closes the date.
    const qint64 same = counts.create(today(), CountScope::All, 0, QString());
    counts.setCounted(same, salt, true, 1 * kKg);
    QCOMPARE(counts.post(same), 0);
    QCOMPARE(stock.closedThrough(), today());
}

void TestStock::countClosesStock()
{
    StockService &stock = s().stock();
    StockCountService &counts = s().counts();
    const qint64 rice = makeIngredient(QStringLiteral("Rice"));
    const QDate d0 = today().addDays(-5);
    const qint64 opening = stock.addOpeningStock(rice, d0, 10 * kKg, 500, QString());

    const QDate countDate = today().addDays(-2);
    const qint64 early = counts.create(today().addDays(-3), CountScope::All, 0, QString());
    const qint64 id = counts.create(countDate, CountScope::All, 0, QString());
    counts.setCounted(id, rice, true, 10 * kKg);
    counts.post(id);
    QCOMPARE(stock.closedThrough(), countDate);

    // FR-I5: nothing can be dated on or before the count any more.
    QVERIFY_EXCEPTION_THROWN(stock.takeOut(rice, countDate, MovementKind::StaffMeal, 1000, 0, QString()), Error);
    QVERIFY_EXCEPTION_THROWN(stock.addOpeningStock(rice, d0, 1000, 0, QString()), Error);
    QVERIFY_EXCEPTION_THROWN(stock.reverse(opening), Error);
    QVERIFY(!stock.canReverse(stock.movement(opening)));
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("INSERT INTO stock_movements (ingredient_id, "
                                                                    "business_date, kind, quantity, value, created_at) "
                                                                    "VALUES (%1, '%2', 'opening', 1000, 0, 'x')")
                                                         .arg(rice)
                                                         .arg(toDateText(countDate))),
                             DatabaseError);
    stock.takeOut(rice, countDate.addDays(1), MovementKind::StaffMeal, 1000, 0, QString());

    // An older draft can't be posted after a later count.
    counts.setCounted(early, rice, true, 1 * kKg);
    QVERIFY_EXCEPTION_THROWN(counts.post(early), Error);
    QVERIFY_EXCEPTION_THROWN(counts.create(countDate.addDays(-1), CountScope::All, 0, QString()), Error);

    // Another count for the same day, such as a second location, can still be posted.
    const qint64 second = counts.create(countDate, CountScope::All, 0, QString());
    counts.setCounted(second, rice, true, 9 * kKg);
    QCOMPARE(counts.post(second), 1);
}

void TestStock::countScopes()
{
    StockCountService &counts = s().counts();
    const qint64 meat = listId(ListKind::IngredientCategory, QStringLiteral("Meat"));
    const qint64 bar = listId(ListKind::Location, QStringLiteral("Bar"));
    makeIngredient(QStringLiteral("Beef"), BaseUnit::Gram, QStringLiteral("kg"), meat);
    makeIngredient(QStringLiteral("Pork"), BaseUnit::Gram, QStringLiteral("kg"), meat);
    Ingredient lime;
    lime.name = QStringLiteral("Lime");
    lime.baseUnit = BaseUnit::Piece;
    lime.displayUnit = QStringLiteral("pcs");
    lime.locationId = bar;
    s().ingredients().create(lime);

    const qint64 byCategory = counts.create(today(), CountScope::Category, meat, QString());
    QCOMPARE(counts.get(byCategory).lines, 2);
    QCOMPARE(counts.get(byCategory).scopeName, QStringLiteral("Meat"));
    const qint64 byLocation = counts.create(today(), CountScope::Location, bar, QString());
    QCOMPARE(counts.get(byLocation).lines, 1);
    QCOMPARE(counts.get(counts.create(today(), CountScope::All, 0, QString())).lines, 3);
    QCOMPARE(counts.list().size(), 3);

    QVERIFY_EXCEPTION_THROWN(counts.create(today(), CountScope::Category, 0, QString()), Error);
    QVERIFY_EXCEPTION_THROWN(counts.create(today(), CountScope::Category, bar, QString()), Error); // wrong kind
    const qint64 empty = s().lists().add(ListKind::Location, QStringLiteral("Empty shelf"));
    QVERIFY_EXCEPTION_THROWN(counts.create(today(), CountScope::Location, empty, QString()), Error);
}

QTEST_GUILESS_MAIN(TestStock)
#include "tst_stock.moc"
