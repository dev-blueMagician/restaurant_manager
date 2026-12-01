#include "demodata.h"
#include "bills.h"
#include "customers.h"
#include "rooms.h"
#include "texts.h"

#include "audit.h"
#include "clock.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"
#include "services.h"

#include <QMap>
#include <QSet>

namespace rm {

namespace {

// A small fixed pseudo-random sequence, so the demo is the same every time.
class Sequence
{
public:
    explicit Sequence(quint32 seed)
        : m_state(seed)
    {
    }
    // A whole number from low to high.
    int between(int low, int high)
    {
        m_state = m_state * 1664525u + 1013904223u;
        return low + int((m_state >> 8) % quint32(high - low + 1));
    }

private:
    quint32 m_state;
};

struct IngredientSpec
{
    const char *name;
    BaseUnit base;
    const char *unit;
    const char *category;
    const char *location;
    const char *reorderLevel;
};

const IngredientSpec kIngredients[] = {
    { "Pork belly", BaseUnit::Gram, "kg", "Meat", "Fridge", "5" },
    { "Chicken thigh", BaseUnit::Gram, "kg", "Meat", "Fridge", "5" },
    { "Prawns", BaseUnit::Gram, "kg", "Seafood", "Freezer", "3" },
    { "Rice", BaseUnit::Gram, "kg", "Dry goods", "Dry store", "20" },
    { "Noodles", BaseUnit::Gram, "kg", "Dry goods", "Dry store", "8" },
    { "Bok choy", BaseUnit::Gram, "kg", "Vegetables", "Fridge", "3" },
    { "Garlic", BaseUnit::Gram, "kg", "Vegetables", "Dry store", "1" },
    { "Soy sauce", BaseUnit::Millilitre, "L", "Sauces and condiments", "Dry store", "2" },
    { "Cooking oil", BaseUnit::Millilitre, "L", "Sauces and condiments", "Dry store", "4" },
    { "Eggs", BaseUnit::Piece, "pcs", "Dairy and eggs", "Fridge", "40" },
    { "Oolong tea leaves", BaseUnit::Gram, "kg", "Drinks", "Dry store", "0.5" },
    { "Mango", BaseUnit::Piece, "pcs", "Fruit", "Fridge", "10" },
};
enum { Pork, Chicken, Prawns, Rice, Noodles, BokChoy, Garlic, Soy, Oil, Eggs, Tea, Mango, IngredientCount };

struct SupplierSpec
{
    const char *name;
    bool foreign;
    int terms;
    int rating;
    const char *contact;
    const char *phone;
};

const SupplierSpec kSuppliers[] = {
    { "Fresh Farm Meats", false, 30, 4, "Mr Lin", "02 2345 6789" },
    { "Ocean Catch Seafood", false, 14, 3, "Ms Chen", "02 2765 4321" },
    { "Golden Grain Trading", false, 30, 5, "Mr Wang", "02 2888 1234" },
    { "Market Greens", false, 7, 4, "Mrs Huang", "0912 345 678" },
    { "Pacific Imports", true, 30, 3, "Ms Lee", "+1 206 555 0100" },
};
enum { FreshFarm, OceanCatch, GoldenGrain, MarketGreens, Pacific, SupplierCount };

// Prices are New Taiwan dollars; they are scaled to another home currency at about 32 to 1.
struct ItemSpec
{
    int ingredient;
    int supplier;
    const char *code;
    const char *pack;
    const char *packSize; // in the ingredient's unit
    qint64 price;         // per pack
};

const ItemSpec kItems[] = {
    { Pork, FreshFarm, "FF-PB5", "Box 5 kg", "5", 1250 },
    { Chicken, FreshFarm, "FF-CT5", "Box 5 kg", "5", 900 },
    { Eggs, FreshFarm, "FF-EG30", "Tray of 30", "30", 180 },
    { Prawns, OceanCatch, "OC-PR2", "Bag 2 kg", "2", 1100 },
    { Rice, GoldenGrain, "GG-RI25", "Sack 25 kg", "25", 1000 },
    { Noodles, GoldenGrain, "GG-ND10", "Case 10 kg", "10", 600 },
    { Soy, GoldenGrain, "GG-SS6", "Case 6 x 1 L", "6", 540 },
    { Oil, GoldenGrain, "GG-OL18", "Tin 18 L", "18", 1080 },
    { Tea, GoldenGrain, "GG-TE1", "Bag 1 kg", "1", 800 },
    { BokChoy, MarketGreens, "MG-BC5", "Crate 5 kg", "5", 250 },
    { Garlic, MarketGreens, "MG-GA1", "Bag 1 kg", "1", 120 },
    { Mango, MarketGreens, "MG-MA12", "Box of 12", "12", 360 },
};
const int kItemCount = int(sizeof(kItems) / sizeof(kItems[0]));

struct LineSpec
{
    int ingredient; // -1 for the prep recipe
    const char *quantity;
    int yield; // basis points
};

struct DishSpec
{
    const char *name;
    int category; // 0 Starters, 1 Mains, 2 Desserts, 3 Drinks
    qint64 price;
    int perDay; // portions on an ordinary day
    LineSpec lines[5];
};

const DishSpec kDishes[] = {
    { "Garlic prawns", 0, 280, 8, { { Prawns, "0.12", 9000 }, { -1, "30 ml", 10000 } } },
    { "Steamed eggs", 0, 90, 10, { { Eggs, "2", 10000 }, { Soy, "10 ml", 10000 } } },
    { "Braised pork rice", 1, 180, 25,
      { { Pork, "0.15", 8500 }, { Rice, "0.15", 10000 }, { Soy, "20 ml", 10000 }, { BokChoy, "0.05", 10000 } } },
    { "Chicken noodle soup", 1, 160, 18,
      { { Chicken, "0.12", 10000 }, { Noodles, "0.15", 10000 }, { BokChoy, "0.06", 10000 } } },
    { "Fried rice with prawns", 1, 200, 20,
      { { Rice, "0.18", 10000 }, { Prawns, "0.06", 10000 }, { Eggs, "1", 10000 }, { Oil, "15 ml", 10000 } } },
    { "Stir-fried bok choy", 1, 120, 12, { { BokChoy, "0.25", 9000 }, { -1, "20 ml", 10000 } } },
    { "Mango pudding", 2, 90, 10, { { Mango, "0.5", 10000 } } },
    { "Oolong tea", 3, 60, 30, { { Tea, "5 g", 10000 } } },
    { "Soy milk", 3, 50, 15, { } },
};
const int kDishCount = int(sizeof(kDishes) / sizeof(kDishes[0]));

qint64 toQuantity(const Ingredient &i, const char *text)
{
    qint64 q = 0;
    if (!parseQuantity(QString::fromLatin1(text), i.baseUnit, i.unit(), &q))
        throw Error(QStringLiteral("Demo data: bad quantity %1 for %2").arg(QString::fromLatin1(text), i.name));
    return q;
}

qint64 listId(Services &s, ListKind kind, const char *name)
{
    for (const ListItem &item : s.lists().items(kind, true)) {
        if (item.name == QLatin1String(name))
            return item.id;
    }
    return 0;
}

} // namespace

const char DemoData::kClerkName[] = "clerk";
const char DemoData::kClerkPassword[] = "noodles 2026";

bool DemoData::canLoad(Services &s)
{
    return scalar(s.database(), QStringLiteral("SELECT (SELECT count(*) FROM ingredients) + (SELECT count(*) FROM suppliers) "
                                               "+ (SELECT count(*) FROM dishes) + (SELECT count(*) FROM sales_days) "
                                               "+ (SELECT count(*) FROM stock_movements) + (SELECT count(*) FROM expenses) "
                                               "+ (SELECT count(*) FROM payments) + (SELECT count(*) FROM prep_recipes) "
                                               "+ (SELECT count(*) FROM bills) + (SELECT count(*) FROM customers) "
                                               "+ (SELECT count(*) FROM rooms)"))
               .toLongLong()
        == 0
        && s.account().hasAccount();
}

void DemoData::load(Services &s)
{
    if (!canLoad(s))
        throw Error(T("demodata.demo_data_can_only_be"));
    const QDate today = localToday(s.clock());
    const QDate start = today.addDays(-59);
    const Currency home = s.currencies().home();
    const bool homeIsTwd = home.code == QLatin1String("TWD");
    // Prices are written in New Taiwan dollars.
    auto homeMoney = [&](qint64 twd) {
        return homeIsTwd ? twd : mulDiv(twd, powerOf10(home.decimals), 32);
    };
    Sequence random(20261115u);

    Transaction transaction(s.database());
    // If loading stops half way, bills go back to updating the day's sales at once.
    struct DeferGuard
    {
        BillService &bills;
        ~DeferGuard() { bills.discardDeferredSales(); }
    } deferGuard{ s.bills() };

    if (s.settings().restaurantAddress().isEmpty())
        s.settings().setRestaurantDetails(s.settings().restaurantName(), QStringLiteral("No. 1, Demo Road\nTaipei"));

    // A second currency with a rate every week.
    const QString foreignCode = home.code == QLatin1String("USD") ? QStringLiteral("EUR") : QStringLiteral("USD");
    if (!s.currencies().find(foreignCode).isValid()) {
        for (const Currency &c : commonCurrencies()) {
            if (c.code == foreignCode)
                s.currencies().add(c);
        }
    }
    const Currency foreign = s.currencies().find(foreignCode);
    const char *const twdRates[] = { "32.10", "31.85", "32.40", "32.05", "31.70" };
    const char *const eurRates[] = { "1.08", "1.09", "1.07", "1.10", "1.06" };
    const char *const otherRates[] = { "0.92", "0.93", "0.91", "0.94", "0.90" };
    const char *const *rates = homeIsTwd ? twdRates : (foreignCode == QLatin1String("EUR") ? eurRates : otherRates);
    for (int week = 0; start.addDays(-7 + week * 7) <= today; ++week) {
        qint64 rate = 0;
        parseRate(QString::fromLatin1(rates[week % 5]), &rate);
        s.currencies().saveRate(foreign.code, start.addDays(-7 + week * 7), rate);
    }

    // FR-M1: customers also pay in a second currency, Chinese yuan (or US dollars where the yuan is the main one).
    const QString secondCode = home.code == QLatin1String("CNY") ? QStringLiteral("USD") : QStringLiteral("CNY");
    if (!s.currencies().find(secondCode).isValid()) {
        for (const Currency &c : commonCurrencies()) {
            if (c.code == secondCode)
                s.currencies().add(c);
        }
    }
    const char *const cnyInTwd[] = { "4.45", "4.43", "4.47", "4.44", "4.46" };
    const char *const usdInCny[] = { "7.20", "7.18", "7.23", "7.21", "7.19" };
    for (int week = 0; start.addDays(-7 + week * 7) <= today; ++week) {
        qint64 rate = 0;
        if (secondCode == QLatin1String("CNY")) {
            parseRate(QString::fromLatin1(cnyInTwd[week % 5]), &rate);
            if (!homeIsTwd)
                rate = mulDiv(rate, 1, 32);
        } else {
            parseRate(QString::fromLatin1(usdInCny[week % 5]), &rate);
        }
        s.currencies().saveRate(secondCode, start.addDays(-7 + week * 7), rate);
    }
    s.currencies().setSecond(secondCode);
    // Prices in the second currency, from the New Taiwan dollar ones, rounded to half a unit (both have 2 decimals).
    auto secondMoney = [&](qint64 twd) {
        const qint64 cents = secondCode == QLatin1String("CNY") ? mulDiv(twd, 10000, 445) : mulDiv(twd, 100, 32);
        return mulDiv(cents, 1, 50) * 50;
    };

    // Ingredients and suppliers.
    QList<qint64> ingredientIds;
    for (const IngredientSpec &spec : kIngredients) {
        Ingredient i;
        i.name = QString::fromLatin1(spec.name);
        i.baseUnit = spec.base;
        i.displayUnit = QString::fromLatin1(spec.unit);
        i.categoryId = listId(s, ListKind::IngredientCategory, spec.category);
        i.locationId = listId(s, ListKind::Location, spec.location);
        i.reorderLevel = toQuantity(i, spec.reorderLevel);
        ingredientIds << s.ingredients().create(i);
    }
    QList<qint64> supplierIds;
    for (const SupplierSpec &spec : kSuppliers) {
        Supplier supplier;
        supplier.name = QString::fromLatin1(spec.name);
        supplier.currency = spec.foreign ? foreign.code : home.code;
        supplier.paymentTerms = spec.terms;
        supplier.rating = spec.rating;
        supplier.contact = QString::fromLatin1(spec.contact);
        supplier.phone = QString::fromLatin1(spec.phone);
        supplierIds << s.suppliers().create(supplier);
    }
    QList<qint64> itemIds;
    QList<qint64> prices; // per pack, in the supplier's currency, as they change
    QList<qint64> packSizes;
    QMap<int, int> itemOfIngredient;
    for (int n = 0; n < kItemCount; ++n) {
        const ItemSpec &spec = kItems[n];
        const Ingredient ingredient = s.ingredients().get(ingredientIds.at(spec.ingredient));
        SupplierItem item;
        item.supplierId = supplierIds.at(spec.supplier);
        item.ingredientId = ingredient.id;
        item.code = QString::fromLatin1(spec.code);
        item.pack = QString::fromLatin1(spec.pack);
        item.packSize = toQuantity(ingredient, spec.packSize);
        itemIds << s.suppliers().addItem(item);
        prices << homeMoney(spec.price);
        packSizes << item.packSize;
        itemOfIngredient[spec.ingredient] = n;
        Ingredient preferred = ingredient;
        preferred.supplierId = item.supplierId;
        s.ingredients().update(preferred);
    }
    // Prawns can also come from abroad, in the other currency.
    {
        const Ingredient prawns = s.ingredients().get(ingredientIds.at(Prawns));
        SupplierItem item;
        item.supplierId = supplierIds.at(Pacific);
        item.ingredientId = prawns.id;
        item.code = QStringLiteral("PI-TP5");
        item.pack = QStringLiteral("Carton 5 kg, frozen");
        item.packSize = toQuantity(prawns, "5");
        item.hasPrice = true;
        item.lastCurrency = foreign.code;
        item.lastPrice = foreign.code == QLatin1String("USD") ? 8000 : 7500;
        s.suppliers().addItem(item);
    }

    // The menu: a prep recipe and nine dishes.
    PrepRecipe sauce;
    sauce.name = QStringLiteral("Garlic sauce");
    sauce.baseUnit = BaseUnit::Millilitre;
    sauce.displayUnit = QStringLiteral("L");
    sauce.yieldQuantity = 1000000; // 1 L a batch
    const struct
    {
        int ingredient;
        const char *quantity;
    } sauceLines[] = { { Garlic, "0.2" }, { Soy, "0.5" }, { Oil, "0.3" } };
    for (const auto &l : sauceLines) {
        RecipeLine line;
        line.componentId = ingredientIds.at(l.ingredient);
        line.quantity = toQuantity(s.ingredients().get(line.componentId), l.quantity);
        sauce.lines << line;
    }
    const qint64 sauceId = s.menu().createPrep(sauce);
    const QList<MenuCategory> categories = s.menu().categories();
    QList<qint64> dishIds;
    for (const DishSpec &spec : kDishes) {
        Dish dish;
        dish.name = QString::fromLatin1(spec.name);
        dish.categoryId = categories.at(qMin(spec.category, categories.size() - 1)).id;
        dish.price = homeMoney(spec.price);
        dish.priceB = secondMoney(spec.price);
        for (const LineSpec &l : spec.lines) {
            if (!l.quantity)
                break;
            RecipeLine line;
            line.yield = l.yield;
            if (l.ingredient < 0) {
                line.kind = ComponentKind::Prep;
                line.componentId = sauceId;
                qint64 q = 0;
                parseQuantity(QString::fromLatin1(l.quantity), BaseUnit::Millilitre, Unit(BaseUnit::Millilitre, QStringLiteral("L"), 3),
                              &q);
                line.quantity = q;
            } else {
                line.componentId = ingredientIds.at(l.ingredient);
                line.quantity = toQuantity(s.ingredients().get(line.componentId), l.quantity);
            }
            dish.lines << line;
        }
        dishIds << s.menu().createDish(dish);
    }

    // What an ordinary day uses, to know when to order.
    QMap<qint64, qint64> dailyUse;
    for (int d = 0; d < kDishCount; ++d) {
        const QMap<qint64, qint64> used = s.menu().ingredientsUsed(s.menu().dish(dishIds.at(d)), kDishes[d].perDay);
        for (auto it = used.constBegin(); it != used.constEnd(); ++it)
            dailyUse[it.key()] += it.value();
    }
    dailyUse[ingredientIds.at(Rice)] += 300000; // staff meals

    // Opening stock: about four days' worth, at the catalogue price.
    for (int n = 0; n < IngredientCount; ++n) {
        const qint64 id = ingredientIds.at(n);
        const int item = itemOfIngredient.value(n);
        const qint64 quantity = qMax<qint64>(dailyUse.value(id) * 4, packSizes.at(item));
        s.stock().addOpeningStock(id, start, quantity, mulDiv(quantity, prices.at(item), packSizes.at(item)),
                                  T("demodata.demo_opening_stock"));
    }

    // Rooms and tables (FR-R6).
    QList<qint64> hallTables, roomTables, terraceTables;
    const qint64 hall = s.rooms().addRoom(T("demodata.main_hall"));
    for (int t = 1; t <= 10; ++t)
        hallTables << s.rooms().addTable(hall, QString::number(t), 4);
    const qint64 privateRoom = s.rooms().addRoom(T("demodata.room_8"));
    for (const char *name : { "A", "B" })
        roomTables << s.rooms().addTable(privateRoom, QLatin1String(name), 10);
    const qint64 terrace = s.rooms().addRoom(T("demodata.terrace"));
    for (int t = 1; t <= 4; ++t)
        terraceTables << s.rooms().addTable(terrace, QStringLiteral("T%1").arg(t), 2);

    // Customers with accounts (FR-K1).
    auto customer = [&](const char *name, const char *phone, const QString &contact, const QString &note) {
        Customer c;
        c.name = QString::fromUtf8(name);
        c.phone = QString::fromLatin1(phone);
        c.contact = contact;
        c.note = note;
        return s.customers().add(c);
    };
    const qint64 chen = customer("Mr Chen", "0912 345 678", QString(), T("demodata.chen_note"));
    const qint64 linTrading = customer("Lin Trading Co.", "02 2345 6789", T("demodata.lin_contact"), T("demodata.lin_note"));
    const qint64 wang = customer("Mrs Wang", "0933 222 111", QString(), QString());
    const qint64 sunrise = customer("Hotel Sunrise", "02 8765 4321", T("demodata.sunrise_contact"), T("demodata.sunrise_note"));

    // A clerk, who enters bills and takes customer payments (FR-U4).
    bool clerkTaken = false;
    for (const User &u : s.account().users(true))
        clerkTaken = clerkTaken || u.username.compare(QLatin1String(kClerkName), Qt::CaseInsensitive) == 0;
    if (!clerkTaken)
        s.account().addUser(QLatin1String(kClerkName), Role::Clerk, QLatin1String(kClerkPassword),
                            QLatin1String(kClerkPassword));

    // A customer pays what they owe, in one currency.
    auto payUp = [&](qint64 customerId, const QDate &date, bool inB, PaymentMethod method) {
        const CustomerBalance b = s.customers().balance(customerId);
        if (!b.owes())
            return;
        CustomerPaymentInput in;
        in.customerId = customerId;
        in.date = date;
        in.method = method;
        if (inB)
            in.amountB = b.owedB;
        else
            in.amountA = b.owedA;
        s.customers().takePayment(in);
    };

    const qint64 spoiled = listId(s, ListKind::WasteReason, "Spoiled");
    const qint64 expired = listId(s, ListKind::WasteReason, "Expired");
    const qint64 damaged = listId(s, ListKind::WasteReason, "Damaged");
    const QSet<QDate> closedDays = QSet<QDate>() << today.addDays(-20) << today.addDays(-8);
    const QDate countDay = today.addDays(-31);
    QList<qint64> prawnReceipts;
    int deliveryNumber = 0;

    for (QDate day = start; day < today; day = day.addDays(1)) {
        const int dayIndex = int(start.daysTo(day));
        // Prices move twice in the two months: some by more than the 5% alert.
        if (dayIndex == 20 || dayIndex == 40) {
            const int changes[][2] = { { Pork, 400 }, { Prawns, 800 }, { Noodles, 600 }, { BokChoy, -500 } };
            for (const auto &c : changes) {
                const int item = itemOfIngredient.value(c[0]);
                prices[item] = mulDiv(prices.at(item), 10000 + c[1], 10000);
            }
        }

        // Deliveries: whatever would run short in the next three days, enough for about eight.
        QMap<int, QList<int>> bySupplier; // supplier, items
        QMap<int, qint64> packsOf;        // item, thousandths of a pack
        for (int n = 0; n < IngredientCount; ++n) {
            const qint64 id = ingredientIds.at(n);
            const qint64 onHand = s.ingredients().get(id).onHand;
            const qint64 use = dailyUse.value(id);
            if (use <= 0 || onHand >= use * 3)
                continue;
            const int item = itemOfIngredient.value(n);
            const qint64 needed = use * 8 - onHand;
            const qint64 packs = (needed + packSizes.at(item) - 1) / packSizes.at(item);
            bySupplier[kItems[item].supplier] << item;
            packsOf[item] = qMax<qint64>(1, packs) * 1000;
        }
        for (auto it = bySupplier.constBegin(); it != bySupplier.constEnd(); ++it) {
            const int supplier = it.key();
            ReceiptInput in;
            in.supplierId = supplierIds.at(supplier);
            in.date = day;
            in.invoiceDate = day;
            in.invoiceNumber = QStringLiteral("%1-%2").arg(QString::fromLatin1(kItems[it.value().first()].code).left(2))
                                   .arg(1000 + ++deliveryNumber);
            in.currency = home.code;
            in.rate = kRateOne;
            // Golden Grain is ordered two days ahead; one delivery in three comes a day late.
            qint64 orderId = 0;
            QMap<qint64, qint64> orderLines;
            if (supplier == GoldenGrain) {
                PurchaseOrder order;
                order.supplierId = in.supplierId;
                order.orderDate = day.addDays(-2);
                order.expectedDate = deliveryNumber % 3 == 0 ? day.addDays(-1) : day;
                order.currency = home.code;
                for (int item : it.value()) {
                    OrderLine line;
                    line.itemId = itemIds.at(item);
                    line.packs = packsOf.value(item);
                    line.price = prices.at(item);
                    order.lines << line;
                }
                orderId = s.orders().create(order);
                s.orders().markSent(orderId);
                for (const OrderLine &line : s.orders().get(orderId).lines)
                    orderLines.insert(line.itemId, line.id);
                in.orderId = orderId;
            }
            for (int item : it.value()) {
                ReceiptLineInput line;
                line.itemId = itemIds.at(item);
                line.packs = packsOf.value(item);
                line.price = prices.at(item);
                line.orderLineId = orderLines.value(line.itemId);
                in.lines << line;
            }
            if (supplier == MarketGreens && dayIndex % 2 == 0)
                in.charges = homeMoney(50); // delivery charge
            const qint64 receiptId = s.receipts().post(in);
            if (supplier == OceanCatch)
                prawnReceipts << receiptId;
        }

        // A carton of prawns from abroad, once a month.
        if (dayIndex == 10 || dayIndex == 40) {
            ReceiptInput in;
            in.supplierId = supplierIds.at(Pacific);
            in.date = day;
            in.invoiceDate = day;
            in.invoiceNumber = QStringLiteral("PI-%1").arg(7700 + dayIndex);
            in.currency = foreign.code;
            ExchangeRate rate;
            s.currencies().rateOn(foreign.code, day, &rate);
            in.rate = rate.rate;
            ReceiptLineInput line;
            line.itemId = s.suppliers().items(in.supplierId).first().id;
            line.packs = 1000;
            line.price = (foreign.code == QLatin1String("USD") ? 8000 : 7500) + dayIndex * 10;
            in.lines << line;
            s.receipts().post(in);
        }

        // The day's bills, except on two days that were never entered (FR-B1).
        if (!closedDays.contains(day)) {
            // The day's sales and stock are brought up to date once, after its last bill.
            s.bills().deferSales(true);
            const int weekday = day.dayOfWeek();
            const int busy = weekday == 5 || weekday == 6 ? 140 : (weekday == 7 ? 120 : (weekday == 1 ? 80 : 100));
            QList<qint64> portions;
            qint64 total = 0;
            for (int d = 0; d < kDishCount; ++d) {
                portions << qMax<qint64>(0, mulDiv(kDishes[d].perDay, busy * random.between(80, 120), 10000));
                total += portions.last();
            }
            // About six portions a bill, each portion on a bill picked at random.
            const int billCount = int(qMax<qint64>(1, total / 6));
            QList<QMap<int, qint64>> onBill;
            for (int b = 0; b < billCount; ++b)
                onBill << QMap<int, qint64>();
            for (int d = 0; d < kDishCount; ++d) {
                for (qint64 p = 0; p < portions.at(d); ++p)
                    onBill[random.between(0, billCount - 1)][d] += 1;
            }
            for (const QMap<int, qint64> &dishes : onBill) {
                if (dishes.isEmpty())
                    continue;
                BillInput bill;
                bill.date = day;
                for (auto it = dishes.constBegin(); it != dishes.constEnd(); ++it) {
                    BillLine line = s.bills().dishLine(dishIds.at(it.key()), it.value());
                    if (it.key() == kDishCount - 2 && weekday == 2) { // tea at a happy-hour price on Tuesdays
                        line.priceA = mulDiv(line.priceA, 8000, 10000);
                        line.priceB = mulDiv(line.priceB, 8000, 10000);
                    }
                    bill.lines << line;
                }
                const int where = random.between(0, 99);
                if (where < 65) {
                    bill.roomId = hall;
                    bill.tableId = hallTables.at(random.between(0, hallTables.size() - 1));
                } else if (where < 80) {
                    bill.roomId = privateRoom;
                    bill.tableId = roomTables.at(random.between(0, roomTables.size() - 1));
                } else if (where < 95) {
                    bill.roomId = terrace;
                    bill.tableId = terraceTables.at(random.between(0, terraceTables.size() - 1));
                } // else a takeaway, with no room
                qint64 totalA = 0, totalB = 0;
                for (const BillLine &line : bill.lines) {
                    totalA += line.amountA();
                    totalB += line.amountB();
                }
                // FR-M3: most pay in the main currency, some in yuan, a few in both; some go on account.
                const int how = random.between(0, 99);
                if (how < 60) {
                    bill.paidNowA = totalA;
                } else if (how < 80) {
                    bill.paidNowB = totalB;
                } else if (how < 88) {
                    bill.paidNowA = totalA / 2;
                    bill.paidNowB = billDue(totalA, totalB, bill.paidNowA, 0).b;
                } else if (how < 94) {
                    bill.customerId = how % 2 == 0 ? chen : wang;
                } else {
                    bill.customerId = sunrise;
                    bill.note = T("demodata.room_service");
                }
                s.bills().save(bill);
            }
            // A catering order every two weeks, on Lin Trading's account (FR-B6).
            if (dayIndex % 14 == 6) {
                BillInput catering;
                catering.date = day;
                catering.customerId = linTrading;
                BillLine line;
                line.description = T("demodata.catering_order");
                line.priceA = homeMoney(1500);
                line.priceB = secondMoney(1500);
                catering.lines << line;
                s.bills().save(catering);
            }
            s.bills().deferSales(false);
        }

        // Customers settle up: the hotel every Sunday in yuan, Lin Trading a week after each order, Mr Chen at the
        // start of each month. Mrs Wang never has, so she shows as overdue.
        if (day.dayOfWeek() == 7)
            payUp(sunrise, day, true, PaymentMethod::BankTransfer);
        if (dayIndex % 14 == 13)
            payUp(linTrading, day, false, PaymentMethod::BankTransfer);
        if (day.day() == 1)
            payUp(chen, day, false, PaymentMethod::Cash);

        // Waste and staff meals, while there is stock.
        auto takeOut = [&](int n, MovementKind kind, const char *quantity, qint64 reason) {
            const Ingredient i = s.ingredients().get(ingredientIds.at(n));
            const qint64 q = toQuantity(i, quantity);
            if (i.onHand >= q)
                s.stock().takeOut(i.id, day, kind, q, reason, QString());
        };
        if (dayIndex % 6 == 3)
            takeOut(BokChoy, MovementKind::Waste, "0.3", spoiled);
        if (dayIndex % 10 == 7)
            takeOut(Prawns, MovementKind::Waste, "0.2", expired);
        if (dayIndex % 15 == 11)
            takeOut(Eggs, MovementKind::Waste, "3", damaged);
        takeOut(Rice, MovementKind::StaffMeal, "0.3", 0);
        if (dayIndex % 7 == 0)
            takeOut(Oil, MovementKind::KitchenUse, "0.5", 0);

        // A count of everything a month ago, which finds some meat and prawns missing.
        if (day == countDay) {
            const qint64 countId = s.counts().create(day, CountScope::All, 0, T("demodata.monthly_count"));
            for (const CountLine &line : s.counts().lines(countId)) {
                qint64 counted = line.expected;
                if (line.ingredientId == ingredientIds.at(Pork) || line.ingredientId == ingredientIds.at(Prawns))
                    counted = mulDiv(line.expected, 9700, 10000);
                s.counts().setCounted(countId, line.ingredientId, true, qMax<qint64>(0, counted));
            }
            s.counts().post(countId);
        }
    }

    // A return of thawed prawns from a recent delivery.
    if (prawnReceipts.size() >= 2) {
        const Receipt r = s.receipts().get(prawnReceipts.at(prawnReceipts.size() - 2));
        if (r.date > countDay) {
            ReturnInput ret;
            ret.receiptLineId = r.lines.first().id;
            ret.date = r.date;
            ret.quantity = toQuantity(s.ingredients().get(ingredientIds.at(Prawns)), "0.5");
            ret.reason = T("demodata.thawed_on_arrival");
            if (s.ingredients().get(ingredientIds.at(Prawns)).onHand >= ret.quantity)
                s.receipts().postReturn(ret);
        }
    }

    // Payments: everything due up to two days ago, except one delivery from Ocean Catch, left overdue.
    QList<Payable> due = s.payments().dueBy(today.addDays(-2));
    qint64 skipped = 0;
    for (const Payable &p : due) {
        if (p.supplierId == supplierIds.at(OceanCatch) && p.dueDate > today.addDays(-10))
            skipped = p.receiptId;
    }
    int reference = 5000;
    for (const Payable &p : due) {
        if (p.receiptId == skipped)
            continue;
        const Payable current = s.payments().payable(p.receiptId);
        if (current.outstanding <= 0)
            continue;
        PaymentInput in;
        in.supplierId = p.supplierId;
        in.date = p.dueDate;
        in.currency = p.currency;
        in.amount = current.outstanding;
        ExchangeRate rate;
        in.rate = p.currency == home.code ? kRateOne : (s.currencies().rateOn(p.currency, p.dueDate, &rate) ? rate.rate : p.rate);
        in.method = p.currency == home.code ? PaymentMethod::BankTransfer : PaymentMethod::Card;
        in.reference = QStringLiteral("TRF-%1").arg(++reference);
        in.autoAllocate = false;
        AllocationInput a;
        a.receiptId = p.receiptId;
        a.amount = current.outstanding;
        in.allocations << a;
        s.payments().record(in);
    }

    // Other expenses.
    const qint64 rent = listId(s, ListKind::ExpenseCategory, "Rent");
    const qint64 utilities = listId(s, ListKind::ExpenseCategory, "Utilities");
    const qint64 wages = listId(s, ListKind::ExpenseCategory, "Wages");
    const qint64 marketing = listId(s, ListKind::ExpenseCategory, "Marketing");
    auto expense = [&](const QDate &date, qint64 category, const QString &description, qint64 twd, PaymentMethod method) {
        if (date < start || date > today || category == 0)
            return;
        ExpenseInput in;
        in.date = date;
        in.categoryId = category;
        in.description = description;
        in.currency = home.code;
        in.amount = homeMoney(twd);
        in.method = method;
        s.expenses().record(in);
    };
    for (QDate month(start.year(), start.month(), 1); month <= today; month = month.addMonths(1)) {
        const QString name = month.toString(QStringLiteral("MMMM yyyy"));
        expense(month, rent, T("demodata.rent_for").arg(name), 35000, PaymentMethod::BankTransfer);
        expense(month.addDays(4), wages, T("demodata.wages_first_half_of").arg(name), 45000, PaymentMethod::BankTransfer);
        expense(month.addDays(9), utilities, T("demodata.electricity_and_water"), 4200, PaymentMethod::BankTransfer);
        expense(month.addDays(19), wages, T("demodata.wages_second_half_of").arg(name), 45000, PaymentMethod::BankTransfer);
    }
    expense(start.addDays(12), marketing, T("demodata.flyers"), 3000, PaymentMethod::Cash);

    // Work in progress: today's count, started but not posted.
    s.counts().create(today, CountScope::All, 0, T("demodata.started_not_finished"));

    s.audit().record(audit::DemoDataLoaded,
                     QStringLiteral("Demo data loaded: two months up to %1, with the clerk %2.")
                         .arg(toDateText(today), QLatin1String(kClerkName)));
    transaction.commit();
}

} // namespace rm
