// Build step 4: the menu, recipes, prep recipes, costing and daily sales (section 7).

#include "audit.h"
#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "error.h"
#include "ingredients.h"
#include "menu.h"
#include "sales.h"
#include "services.h"
#include "settings.h"
#include "stock.h"
#include "stockcount.h"
#include "suppliers.h"
#include "testsupport.h"

#include <QScopedPointer>
#include <QTemporaryDir>
#include <QtTest>

using namespace rm;
using namespace rm::test;

namespace {

const qint64 kKg = 1000000;
const qint64 kLitre = 1000000;

RecipeLine ingredientLine(qint64 id, qint64 quantity, int yield = 10000)
{
    RecipeLine line;
    line.kind = ComponentKind::Ingredient;
    line.componentId = id;
    line.quantity = quantity;
    line.yield = yield;
    return line;
}

RecipeLine prepLine(qint64 id, qint64 quantity)
{
    RecipeLine line;
    line.kind = ComponentKind::Prep;
    line.componentId = id;
    line.quantity = quantity;
    return line;
}

} // namespace

class TestSales : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void menuCategories();
    void dishWithYield();
    void prepRecipes();
    void recipeCannotUseItself();
    void costingFallsBackToCatalogue();
    void targetFoodCost();
    void dishRules();

    void saveDay();
    void editDay();
    void dishWithoutRecipe();
    void belowZeroIsAllowed();
    void closedDayIsFixed();
    void sheetAndCalendar();

private:
    Services &s() { return *m_services; }
    QDate today() const { return localToday(m_clock); }
    qint64 ingredient(const QString &name, BaseUnit base, const QString &unit);
    qint64 mainsId();
    qint64 grilledFish(qint64 price = 450);
    qint64 tomatoSauce();
    qint64 pasta(qint64 sauceId);
    SalesDayInput dayInput(const QDate &date);
    void addSale(SalesDayInput *input, qint64 dishId, qint64 quantity, qint64 price);

    QScopedPointer<QTemporaryDir> m_dir;
    FakeClock m_clock;
    QScopedPointer<Services> m_services;
    qint64 m_fish = 0, m_tomato = 0, m_oil = 0;
};

void TestSales::initTestCase()
{
    useFastPasswordHashing();
}

void TestSales::init()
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

    m_fish = ingredient(QStringLiteral("Fish"), BaseUnit::Gram, QStringLiteral("kg"));
    m_tomato = ingredient(QStringLiteral("Tomato"), BaseUnit::Gram, QStringLiteral("kg"));
    m_oil = ingredient(QStringLiteral("Oil"), BaseUnit::Millilitre, QStringLiteral("L"));
    const QDate start = today().addDays(-20);
    s().stock().addOpeningStock(m_fish, start, 10 * kKg, 3000, QString());    // 300 per kg
    s().stock().addOpeningStock(m_tomato, start, 5 * kKg, 500, QString());    // 100 per kg
    s().stock().addOpeningStock(m_oil, start, 2 * kLitre, 200, QString());    // 100 per litre
}

void TestSales::cleanup()
{
    m_services.reset();
    m_dir.reset();
}

qint64 TestSales::ingredient(const QString &name, BaseUnit base, const QString &unit)
{
    Ingredient i;
    i.name = name;
    i.baseUnit = base;
    i.displayUnit = unit;
    return s().ingredients().create(i);
}

qint64 TestSales::mainsId()
{
    for (const MenuCategory &c : s().menu().categories()) {
        if (c.name == QLatin1String("Mains"))
            return c.id;
    }
    return 0;
}

qint64 TestSales::grilledFish(qint64 price)
{
    Dish dish;
    dish.name = QStringLiteral("Grilled fish");
    dish.categoryId = mainsId();
    dish.price = price;
    dish.lines << ingredientLine(m_fish, 200000, 8000); // 200 g at 80% yield uses 250 g
    return s().menu().createDish(dish);
}

qint64 TestSales::tomatoSauce()
{
    PrepRecipe sauce;
    sauce.name = QStringLiteral("Tomato sauce");
    sauce.baseUnit = BaseUnit::Millilitre;
    sauce.displayUnit = QStringLiteral("L");
    sauce.yieldQuantity = 2 * kLitre; // a batch makes 2 L
    sauce.lines << ingredientLine(m_tomato, 1 * kKg) << ingredientLine(m_oil, 100000); // 1 kg tomato, 100 ml oil
    return s().menu().createPrep(sauce);
}

qint64 TestSales::pasta(qint64 sauceId)
{
    Dish dish;
    dish.name = QStringLiteral("Pasta");
    dish.categoryId = mainsId();
    dish.price = 200;
    dish.lines << prepLine(sauceId, 100000); // 100 ml of sauce
    return s().menu().createDish(dish);
}

SalesDayInput TestSales::dayInput(const QDate &date)
{
    SalesDayInput input;
    input.date = date;
    return input;
}

void TestSales::addSale(SalesDayInput *input, qint64 dishId, qint64 quantity, qint64 price)
{
    SalesLineInput line;
    line.dishId = dishId;
    line.quantity = quantity;
    line.unitPrice = price;
    input->lines << line;
}

// --- Menu and recipes ---

void TestSales::menuCategories()
{
    MenuService &menu = s().menu();
    QList<MenuCategory> list = menu.categories();
    QCOMPARE(list.size(), 4);
    QCOMPARE(list.first().name, QStringLiteral("Starters"));
    const qint64 soups = menu.addCategory(QStringLiteral(" Soups "));
    QCOMPARE(menu.categories().last().name, QStringLiteral("Soups"));
    QVERIFY_EXCEPTION_THROWN(menu.addCategory(QStringLiteral("mains")), Error);
    menu.moveCategory(soups, -1);
    QCOMPARE(menu.categories().at(3).name, QStringLiteral("Soups"));
    menu.renameCategory(soups, QStringLiteral("Soups and stews"));
    menu.setCategoryActive(soups, false);
    QCOMPARE(menu.categories().size(), 4);
    QCOMPARE(menu.categories(true).size(), 5);
    menu.removeCategory(soups);
    QCOMPARE(menu.categories(true).size(), 4);

    grilledFish();
    QVERIFY(menu.isCategoryUsed(mainsId()));
    QVERIFY_EXCEPTION_THROWN(menu.removeCategory(mainsId()), Error);
}

void TestSales::dishWithYield()
{
    const qint64 id = grilledFish();
    const Dish dish = s().menu().dish(id);
    QCOMPARE(dish.categoryName, QStringLiteral("Mains"));
    QCOMPARE(dish.lines.size(), 1);
    QCOMPARE(dish.lines.first().componentName, QStringLiteral("Fish"));
    QCOMPARE(dish.lines.first().used(), qint64(250000)); // FR-R2: 200 g at 80% uses 250 g

    // FR-R4: 250 g at 300 per kg is 75; 75 of 450 is 16.67%.
    const DishCosting costing = s().menu().costDish(dish);
    QVERIFY(costing.hasRecipe);
    QVERIFY(costing.costing.complete);
    QCOMPARE(costing.costing.cost, qint64(75));
    QCOMPARE(costing.foodCost, qint64(1667));
    QCOMPARE(costing.margin, qint64(375));
    QVERIFY(!costing.aboveTarget);
    QCOMPARE(s().menu().ingredientsUsed(dish, 4).value(m_fish), qint64(1 * kKg));
}

void TestSales::prepRecipes()
{
    const qint64 sauceId = tomatoSauce();
    const PrepRecipe sauce = s().menu().prep(sauceId);
    QCOMPARE(sauce.unit().symbol, QStringLiteral("L"));
    // A batch: 1 kg tomato (100) and 100 ml oil (10).
    QCOMPARE(s().menu().costPrep(sauce).cost, qint64(110));

    const Dish dish = s().menu().dish(pasta(sauceId));
    // 100 ml of the 2 L batch: 50 g tomato (5) and 5 ml oil (0.5, rounded up).
    QCOMPARE(s().menu().costDish(dish).costing.cost, qint64(6));
    // FR-R3: prep recipes are broken down into raw ingredients.
    const QMap<qint64, qint64> used = s().menu().ingredientsUsed(dish, 10);
    QCOMPARE(used.size(), 2);
    QCOMPARE(used.value(m_tomato), qint64(500000));
    QCOMPARE(used.value(m_oil), qint64(50000));
    QCOMPARE(s().menu().prepUseCount(sauceId), 1);
    QVERIFY_EXCEPTION_THROWN(s().menu().removePrep(sauceId), Error);

    // A prep recipe used by others can't change how it is measured.
    PrepRecipe changed = s().menu().prep(sauceId);
    changed.baseUnit = BaseUnit::Gram;
    changed.displayUnit = QStringLiteral("kg");
    QVERIFY_EXCEPTION_THROWN(s().menu().updatePrep(changed), Error);
}

void TestSales::recipeCannotUseItself()
{
    MenuService &menu = s().menu();
    const qint64 sauce = tomatoSauce();
    PrepRecipe base;
    base.name = QStringLiteral("Pizza base sauce");
    base.yieldQuantity = kLitre;
    base.lines << prepLine(sauce, 500000);
    const qint64 baseId = menu.createPrep(base);

    // Tomato sauce using pizza base sauce, which uses tomato sauce, is refused (FR-R3).
    PrepRecipe loop = menu.prep(sauce);
    loop.lines << prepLine(baseId, 100000);
    QVERIFY_EXCEPTION_THROWN(menu.updatePrep(loop), Error);
    // So is using itself directly.
    PrepRecipe self = menu.prep(sauce);
    self.lines << prepLine(sauce, 100000);
    QVERIFY_EXCEPTION_THROWN(menu.updatePrep(self), Error);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("INSERT INTO recipe_lines (prep_id, uses_prep_id, "
                                                                    "quantity) VALUES (%1, %1, 1)").arg(sauce)),
                             DatabaseError);
    QCOMPARE(menu.prep(sauce).lines.size(), 2);
}

void TestSales::costingFallsBackToCatalogue()
{
    // FR-R4: no stock history means the latest catalogue price; neither means "no cost".
    const qint64 saffron = ingredient(QStringLiteral("Saffron"), BaseUnit::Gram, QStringLiteral("g"));
    const qint64 truffle = ingredient(QStringLiteral("Truffle"), BaseUnit::Gram, QStringLiteral("g"));
    Supplier supplier;
    supplier.name = QStringLiteral("Spice Co");
    supplier.currency = QStringLiteral("TWD");
    SupplierItem item;
    item.supplierId = s().suppliers().create(supplier);
    item.ingredientId = saffron;
    item.packSize = 10000; // 10 g
    item.hasPrice = true;
    item.lastPrice = 500;
    item.lastCurrency = QStringLiteral("TWD");
    s().suppliers().addItem(item);

    qint64 value = 0, quantity = 0;
    QVERIFY(s().menu().unitCost(saffron, &value, &quantity));
    QCOMPARE(value, qint64(500));
    QCOMPARE(quantity, qint64(10000));
    QVERIFY(!s().menu().unitCost(truffle, &value, &quantity));

    Dish dish;
    dish.name = QStringLiteral("Risotto");
    dish.price = 600;
    dish.lines << ingredientLine(saffron, 1000) << ingredientLine(truffle, 5000);
    const DishCosting costing = s().menu().costDish(s().menu().dish(s().menu().createDish(dish)));
    QCOMPARE(costing.costing.cost, qint64(50)); // 1 g of saffron
    QVERIFY(!costing.costing.complete);
    QCOMPARE(costing.costing.missing, QStringList() << QStringLiteral("Truffle"));
}

void TestSales::targetFoodCost()
{
    const qint64 id = grilledFish(200); // 75 of 200 is 37.5%
    QVERIFY(s().menu().costDish(s().menu().dish(id)).aboveTarget);
    s().settings().setTargetFoodCostBasisPoints(4000);
    QVERIFY(!s().menu().costDish(s().menu().dish(id)).aboveTarget);
    QVERIFY_EXCEPTION_THROWN(s().settings().setTargetFoodCostBasisPoints(0), Error);
    QCOMPARE(s().settings().targetFoodCostBasisPoints(), 4000);
}

void TestSales::dishRules()
{
    MenuService &menu = s().menu();
    const qint64 id = grilledFish();
    QVERIFY_EXCEPTION_THROWN(grilledFish(), Error); // the same name
    Dish dish = menu.dish(id);
    dish.price = -1;
    QVERIFY_EXCEPTION_THROWN(menu.updateDish(dish), Error);
    dish.price = 480;
    dish.lines << ingredientLine(m_fish, 1000); // the same ingredient twice
    QVERIFY_EXCEPTION_THROWN(menu.updateDish(dish), Error);
    dish.lines.removeLast();
    dish.lines.first().yield = 0;
    QVERIFY_EXCEPTION_THROWN(menu.updateDish(dish), Error);
    dish.lines.first().yield = 9000;
    menu.updateDish(dish);
    QCOMPARE(menu.dish(id).price, qint64(480));
    // FR-A6: price and recipe changes are audited.
    bool priceLogged = false, recipeLogged = false;
    for (const AuditLog::Entry &e : s().audit().recent(5)) {
        priceLogged |= e.action == QLatin1String(audit::MenuChanged) && e.details.contains(QStringLiteral("TWD 480"));
        recipeLogged |= e.action == QLatin1String(audit::RecipeChanged);
    }
    QVERIFY(priceLogged);
    QVERIFY(recipeLogged);

    // A dish never sold can be deleted; an ingredient on a recipe can't.
    QVERIFY(!menu.isDishUsed(id));
    QVERIFY(s().ingredients().hasHistory(m_fish));
    menu.removeDish(id);
    QVERIFY_EXCEPTION_THROWN(menu.dish(id), Error);
}

// --- Daily sales ---

void TestSales::saveDay()
{
    const qint64 fishId = grilledFish();
    const qint64 pastaId = pasta(tomatoSauce());
    const QDate date = today().addDays(-2);
    SalesDayInput input = dayInput(date);
    addSale(&input, fishId, 4, 450);
    addSale(&input, pastaId, 10, 180); // promotion price for the day
    input.otherRevenue = 300;
    input.otherNote = QStringLiteral("Drinks at the bar");
    s().sales().save(input);

    const SalesDay day = s().sales().day(date);
    QVERIFY(day.saved);
    QCOMPARE(day.lines.size(), 2);
    QCOMPARE(day.dishRevenue(), qint64(1800 + 1800));
    QCOMPARE(day.total(), qint64(3900));
    QCOMPARE(day.portions(), qint64(14));
    QCOMPARE(day.otherNote, QStringLiteral("Drinks at the bar"));
    QCOMPARE(day.lines.at(0).dishName, QStringLiteral("Grilled fish"));
    QCOMPARE(day.lines.at(0).cost, qint64(300));  // 4 x 75
    QCOMPARE(day.lines.at(1).cost, qint64(60));   // 10 x 6
    QCOMPARE(day.lines.at(1).unitPrice, qint64(180));

    // FR-S2: the stock the recipes say was used, at the average cost.
    QCOMPARE(s().ingredients().get(m_fish).onHand, 9 * kKg);
    QCOMPARE(s().ingredients().get(m_fish).stockValue, qint64(2700));
    QCOMPARE(s().ingredients().get(m_tomato).onHand, qint64(4500000));
    QCOMPARE(s().ingredients().get(m_oil).onHand, qint64(1950000));
    MovementFilter filter;
    filter.kinds << MovementKind::Sale;
    QCOMPARE(s().stock().movements(filter).size(), 3);
    QCOMPARE(s().audit().recent(1).at(0).action, QString::fromLatin1(audit::SalesSaved));
    QVERIFY(s().sales().hasSales(date));
}

void TestSales::editDay()
{
    const qint64 fishId = grilledFish();
    const qint64 pastaId = pasta(tomatoSauce());
    const QDate date = today().addDays(-2);
    SalesDayInput input = dayInput(date);
    addSale(&input, fishId, 4, 450);
    addSale(&input, pastaId, 10, 200);
    s().sales().save(input);

    // The recipe changes afterwards: 240 g at 80% now uses 300 g.
    Dish fish = s().menu().dish(fishId);
    fish.lines.first().quantity = 240000;
    s().menu().updateDish(fish);

    // FR-S3: a changed line is reversed exactly and redone with the current recipe; an unchanged line is left.
    SalesDayInput changed = dayInput(date);
    addSale(&changed, fishId, 5, 450);
    addSale(&changed, pastaId, 10, 190); // only the price changes
    s().sales().save(changed);
    QCOMPARE(s().ingredients().get(m_fish).onHand, 10 * kKg - 5 * 300000);
    QCOMPARE(s().ingredients().get(m_tomato).onHand, qint64(4500000)); // untouched
    MovementFilter filter;
    filter.kinds << MovementKind::Sale;
    filter.ingredientId = m_fish;
    const QList<Movement> fishMoves = s().stock().movements(filter);
    QCOMPARE(fishMoves.size(), 3); // the original, its exact reversal and the new one
    QCOMPARE(fishMoves.at(1).reversesId, fishMoves.at(2).id);
    QCOMPARE(fishMoves.at(1).quantity, -fishMoves.at(2).quantity);
    QCOMPARE(fishMoves.at(1).value, -fishMoves.at(2).value);
    QCOMPARE(s().sales().day(date).lines.at(1).revenue, qint64(1900));

    // Leaving a dish off takes its sales and stock back out.
    SalesDayInput fewer = dayInput(date);
    addSale(&fewer, fishId, 5, 450);
    s().sales().save(fewer);
    QCOMPARE(s().sales().day(date).lines.size(), 1);
    QCOMPARE(s().ingredients().get(m_tomato).onHand, 5 * kKg);
    QCOMPARE(s().ingredients().get(m_oil).onHand, 2 * kLitre);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("DELETE FROM sales_lines")), DatabaseError);
}

void TestSales::dishWithoutRecipe()
{
    Dish tea;
    tea.name = QStringLiteral("Tea");
    tea.price = 50;
    const qint64 teaId = s().menu().createDish(tea);
    QVERIFY(!s().menu().costDish(s().menu().dish(teaId)).hasRecipe);

    // FR-R5: it can be sold; it uses no stock and is marked as having no recipe.
    SalesDayInput input = dayInput(today());
    addSale(&input, teaId, 20, 50);
    s().sales().save(input);
    const SalesDay day = s().sales().day(today());
    QCOMPARE(day.lines.first().revenue, qint64(1000));
    QVERIFY(!day.lines.first().hasRecipe);
    MovementFilter filter;
    filter.kinds << MovementKind::Sale;
    QVERIFY(s().stock().movements(filter).isEmpty());
    QVERIFY(s().menu().isDishUsed(teaId));
    QVERIFY_EXCEPTION_THROWN(s().menu().removeDish(teaId), Error);
}

void TestSales::belowZeroIsAllowed()
{
    // FR-I7: sales consumption may take stock below zero; that is flagged, never blocked.
    const qint64 fishId = grilledFish();
    SalesDayInput input = dayInput(today());
    addSale(&input, fishId, 50, 450); // 12.5 kg, with 10 kg on hand
    s().sales().save(input);
    const Ingredient fish = s().ingredients().get(m_fish);
    QCOMPARE(fish.onHand, -2500000LL);
    QCOMPARE(fish.stockValue, qint64(-750)); // the 2.5 kg beyond at the last average cost
}

void TestSales::closedDayIsFixed()
{
    const qint64 fishId = grilledFish();
    const QDate date = today().addDays(-3);
    SalesDayInput input = dayInput(date);
    addSale(&input, fishId, 2, 450);
    s().sales().save(input);
    const qint64 count = s().counts().create(today().addDays(-1), CountScope::All, 0, QString());
    s().counts().post(count);

    SalesDayInput changed = dayInput(date);
    addSale(&changed, fishId, 3, 450);
    QVERIFY_EXCEPTION_THROWN(s().sales().save(changed), Error);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("UPDATE sales_lines SET quantity = 9, revenue = 4050")),
                             DatabaseError);
    QVERIFY_EXCEPTION_THROWN(s().sales().save(dayInput(today().addDays(1))), Error); // the future
    QCOMPARE(s().sales().day(date).lines.first().quantity, qint64(2));
}

void TestSales::sheetAndCalendar()
{
    const qint64 fishId = grilledFish();
    Dish tea;
    tea.name = QStringLiteral("Tea");
    tea.price = 50;
    const qint64 teaId = s().menu().createDish(tea);

    // The sheet lists every active dish at its menu price.
    SalesDay sheet = s().sales().sheet(today());
    QVERIFY(!sheet.saved);
    QCOMPARE(sheet.lines.size(), 2);
    QCOMPARE(sheet.lines.first().dishName, QStringLiteral("Grilled fish")); // Mains comes before no category
    QCOMPARE(sheet.lines.first().unitPrice, qint64(450));

    SalesDayInput input = dayInput(today().addDays(-1));
    addSale(&input, teaId, 3, 45);
    s().sales().save(input);
    s().menu().setDishActive(teaId, false);
    sheet = s().sales().sheet(today().addDays(-1));
    QVERIFY(sheet.saved);
    QCOMPARE(sheet.lines.size(), 2); // grilled fish, and tea, inactive but sold that day
    QCOMPARE(sheet.lines.last().quantity, qint64(3));
    QCOMPARE(sheet.lines.last().unitPrice, qint64(45));
    QCOMPARE(sheet.lines.first().quantity, qint64(0));
    Q_UNUSED(fishId);

    // FR-S4: which days have sales, and which don't.
    SalesDayInput another = dayInput(today().addDays(-4));
    s().sales().save(another); // a day saved with no sales still counts as entered
    QCOMPARE(s().sales().daysWithSales(today().addDays(-6), today()),
             QList<QDate>() << today().addDays(-4) << today().addDays(-1));
    QCOMPARE(s().sales().daysWithoutSales(today().addDays(-6), today()).size(), 5);
}

QTEST_GUILESS_MAIN(TestSales)
#include "tst_sales.moc"
