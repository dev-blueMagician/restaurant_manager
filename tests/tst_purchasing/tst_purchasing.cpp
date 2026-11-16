// Build step 3: suppliers, the catalogue, purchase orders, deliveries and returns (section 6).

#include "audit.h"
#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "error.h"
#include "ingredients.h"
#include "orders.h"
#include "receipts.h"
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

const qint64 kLitre = 1000000; // thousandths of a millilitre in a litre
const qint64 kKg = 1000000;
const qint64 kPack = 1000; // thousandths of a pack

qint64 rate(const char *text)
{
    qint64 value = 0;
    parseRate(QString::fromLatin1(text), &value);
    return value;
}

} // namespace

class TestPurchasing : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void suppliers();
    void supplierRules();
    void preferredSupplier();
    void catalogue();
    void priceComparison();

    void orders();
    void orderRules();
    void orderHtml();
    void ordersFromLowStock();

    void directDelivery();
    void foreignDelivery();
    void deliveryAgainstOrder();
    void deliveryRules();
    void priceAlerts();
    void reverseDelivery();
    void deliveriesAreProtected();

    void returns();
    void currencyFixedOnceUsed();

private:
    Services &s() { return *m_services; }
    QDate today() const { return localToday(m_clock); }
    qint64 addSupplier(const QString &name, const QString &currency, int terms = 30);
    qint64 addItem(qint64 supplierId, qint64 ingredientId, const QString &pack, qint64 packSize,
                   const QString &code = QString());
    ReceiptInput delivery(qint64 supplierId, const QDate &date, const QString &currency = QStringLiteral("TWD"));
    void addLine(ReceiptInput *input, qint64 itemId, qint64 packs, qint64 price, qint64 orderLineId = 0);

    QScopedPointer<QTemporaryDir> m_dir;
    FakeClock m_clock;
    QScopedPointer<Services> m_services;
    qint64 m_milk = 0;  // in ml, shown in L
    qint64 m_flour = 0; // in g, shown in kg
    qint64 m_farm = 0;  // a TWD supplier, 30 days
    qint64 m_global = 0; // a USD supplier, 14 days
    qint64 m_farmMilk = 0;
    qint64 m_farmFlour = 0;
    qint64 m_globalMilk = 0;
};

void TestPurchasing::initTestCase()
{
    useFastPasswordHashing();
}

void TestPurchasing::init()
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
    s().settings().setRestaurantDetails(QStringLiteral("Golden Dragon"), QStringLiteral("1 Main St\nTaipei"));
    s().currencies().add(Currency(QStringLiteral("USD"), QStringLiteral("US dollar"), QStringLiteral("$"), 2));
    s().currencies().saveRate(QStringLiteral("USD"), today().addDays(-30), rate("32"));

    Ingredient milk;
    milk.name = QStringLiteral("Milk");
    milk.baseUnit = BaseUnit::Millilitre;
    milk.displayUnit = QStringLiteral("L");
    m_milk = s().ingredients().create(milk);
    Ingredient flour;
    flour.name = QStringLiteral("Flour");
    flour.displayUnit = QStringLiteral("kg");
    m_flour = s().ingredients().create(flour);

    m_farm = addSupplier(QStringLiteral("Fresh Farm"), QStringLiteral("TWD"), 30);
    m_global = addSupplier(QStringLiteral("Global Foods"), QStringLiteral("USD"), 14);
    m_farmMilk = addItem(m_farm, m_milk, QStringLiteral("Case 6 x 1 L"), 6 * kLitre, QStringLiteral("M6"));
    m_farmFlour = addItem(m_farm, m_flour, QStringLiteral("Bag 25 kg"), 25 * kKg, QStringLiteral("F25"));
    m_globalMilk = addItem(m_global, m_milk, QStringLiteral("Case 12 x 1 L"), 12 * kLitre);
}

void TestPurchasing::cleanup()
{
    m_services.reset();
    m_dir.reset();
}

qint64 TestPurchasing::addSupplier(const QString &name, const QString &currency, int terms)
{
    Supplier supplier;
    supplier.name = name;
    supplier.currency = currency;
    supplier.paymentTerms = terms;
    return s().suppliers().create(supplier);
}

qint64 TestPurchasing::addItem(qint64 supplierId, qint64 ingredientId, const QString &pack, qint64 packSize,
                               const QString &code)
{
    SupplierItem item;
    item.supplierId = supplierId;
    item.ingredientId = ingredientId;
    item.pack = pack;
    item.packSize = packSize;
    item.code = code;
    return s().suppliers().addItem(item);
}

ReceiptInput TestPurchasing::delivery(qint64 supplierId, const QDate &date, const QString &currency)
{
    ReceiptInput input;
    input.supplierId = supplierId;
    input.date = date;
    input.invoiceDate = date;
    input.invoiceNumber = QStringLiteral("INV-1");
    input.currency = currency;
    return input;
}

void TestPurchasing::addLine(ReceiptInput *input, qint64 itemId, qint64 packs, qint64 price, qint64 orderLineId)
{
    ReceiptLineInput line;
    line.itemId = itemId;
    line.packs = packs;
    line.price = price;
    line.orderLineId = orderLineId;
    input->lines << line;
}

// --- Suppliers and catalogue ---

void TestPurchasing::suppliers()
{
    SupplierService &suppliers = s().suppliers();
    const QList<Supplier> list = suppliers.list();
    QCOMPARE(list.size(), 2);
    QCOMPARE(list.first().name, QStringLiteral("Fresh Farm"));

    Supplier farm = suppliers.get(m_farm);
    farm.contact = QStringLiteral("Mr Lin");
    farm.phone = QStringLiteral("02 1234 5678");
    farm.email = QStringLiteral("orders@freshfarm.example");
    farm.rating = 4;
    suppliers.update(farm);
    QCOMPARE(suppliers.get(m_farm).rating, 4);
    QCOMPARE(suppliers.get(m_farm).email, QStringLiteral("orders@freshfarm.example"));

    QVERIFY(suppliers.isUsed(m_farm)); // it has catalogue items
    QVERIFY_EXCEPTION_THROWN(suppliers.remove(m_farm), Error);
    const qint64 unused = addSupplier(QStringLiteral("Unused"), QStringLiteral("TWD"));
    suppliers.remove(unused);
    QVERIFY_EXCEPTION_THROWN(suppliers.get(unused), Error);

    suppliers.setActive(m_global, false);
    QCOMPARE(suppliers.list().size(), 1);
    QCOMPARE(suppliers.list(true).size(), 2);
    QCOMPARE(s().audit().recent(1).at(0).action, QString::fromLatin1(audit::SupplierChanged));
}

void TestPurchasing::supplierRules()
{
    QVERIFY_EXCEPTION_THROWN(addSupplier(QStringLiteral("fresh farm"), QStringLiteral("TWD")), Error); // duplicate
    QVERIFY_EXCEPTION_THROWN(addSupplier(QStringLiteral("  "), QStringLiteral("TWD")), Error);
    QVERIFY_EXCEPTION_THROWN(addSupplier(QStringLiteral("Euro Co"), QStringLiteral("EUR")), Error); // no such currency
    QVERIFY_EXCEPTION_THROWN(addSupplier(QStringLiteral("Slow Co"), QStringLiteral("TWD"), 400), Error);
    Supplier bad;
    bad.name = QStringLiteral("Bad");
    bad.currency = QStringLiteral("TWD");
    bad.rating = 6;
    QVERIFY_EXCEPTION_THROWN(s().suppliers().create(bad), Error);
    bad.rating = 0;
    bad.email = QStringLiteral("not an address");
    QVERIFY_EXCEPTION_THROWN(s().suppliers().create(bad), Error);
    // A deactivated currency can't be a supplier's currency.
    s().currencies().setActive(QStringLiteral("USD"), false);
    QVERIFY_EXCEPTION_THROWN(addSupplier(QStringLiteral("US Co"), QStringLiteral("USD")), Error);
}

void TestPurchasing::preferredSupplier()
{
    Ingredient milk = s().ingredients().get(m_milk);
    milk.supplierId = m_farm;
    s().ingredients().update(milk);
    QCOMPARE(s().ingredients().get(m_milk).supplierName, QStringLiteral("Fresh Farm"));

    s().suppliers().setActive(m_global, false);
    Ingredient flour = s().ingredients().get(m_flour);
    flour.supplierId = m_global;
    QVERIFY_EXCEPTION_THROWN(s().ingredients().update(flour), Error);
}

void TestPurchasing::catalogue()
{
    SupplierService &suppliers = s().suppliers();
    const SupplierItem milk = suppliers.item(m_farmMilk);
    QCOMPARE(milk.packSize, 6 * kLitre);
    QCOMPARE(milk.unit.symbol, QStringLiteral("L"));
    QCOMPARE(milk.description(), QStringLiteral("Milk, Case 6 x 1 L (M6)"));
    QVERIFY(!milk.hasPrice);
    QCOMPARE(suppliers.items(m_farm).size(), 2);
    QCOMPARE(suppliers.itemsForIngredient(m_milk).size(), 2);

    // A quoted price in a foreign currency is valued at the latest rate.
    SupplierItem global = suppliers.item(m_globalMilk);
    global.hasPrice = true;
    global.lastPrice = 3000; // USD 30.00
    global.lastCurrency = QStringLiteral("USD");
    suppliers.updateItem(global);
    global = suppliers.item(m_globalMilk);
    QCOMPARE(global.lastPriceHome, qint64(960)); // 30 x 32
    QCOMPARE(global.lastPriceDate, today());
    QCOMPARE(global.homePricePerUnit(), qint64(80)); // per litre

    QVERIFY_EXCEPTION_THROWN(addItem(m_farm, m_milk, QStringLiteral("x"), 1000, QStringLiteral("m6")), Error);
    QVERIFY_EXCEPTION_THROWN(addItem(m_farm, m_milk, QStringLiteral("x"), 0), Error);
    s().suppliers().setActive(m_global, false);
    QVERIFY_EXCEPTION_THROWN(addItem(m_global, m_flour, QStringLiteral("x"), 1000), Error);

    const qint64 spare = addItem(m_farm, m_flour, QStringLiteral("Bag 1 kg"), kKg);
    QVERIFY(!suppliers.isItemUsed(spare));
    suppliers.removeItem(spare);
    QVERIFY_EXCEPTION_THROWN(suppliers.item(spare), Error);
}

void TestPurchasing::priceComparison()
{
    SupplierService &suppliers = s().suppliers();
    SupplierItem farm = suppliers.item(m_farmMilk);
    farm.hasPrice = true;
    farm.lastPrice = 450; // NT$ 450 for 6 L = 75 per litre
    farm.lastCurrency = QStringLiteral("TWD");
    suppliers.updateItem(farm);
    SupplierItem global = suppliers.item(m_globalMilk);
    global.hasPrice = true;
    global.lastPrice = 3000; // USD 30 for 12 L = NT$ 80 per litre
    global.lastCurrency = QStringLiteral("USD");
    suppliers.updateItem(global);

    const QList<SupplierItem> compared = suppliers.compare(m_milk);
    QCOMPARE(compared.size(), 2);
    QCOMPARE(compared.at(0).supplierName, QStringLiteral("Fresh Farm"));
    QCOMPARE(compared.at(0).homePricePerUnit(), qint64(75));
    QCOMPARE(compared.at(1).homePricePerUnit(), qint64(80));
    QVERIFY(suppliers.compare(m_flour).isEmpty()); // no prices yet
}

// --- Orders ---

void TestPurchasing::orders()
{
    OrderService &orders = s().orders();
    PurchaseOrder order;
    order.supplierId = m_farm;
    order.orderDate = today();
    order.expectedDate = today().addDays(2);
    OrderLine flour;
    flour.itemId = m_farmFlour;
    flour.packs = 4 * kPack;
    flour.price = 900;
    OrderLine milk;
    milk.itemId = m_farmMilk;
    milk.packs = 2500; // two and a half cases
    milk.price = 300;
    order.lines << flour << milk;
    const qint64 id = orders.create(order);

    PurchaseOrder got = orders.get(id);
    QCOMPARE(got.number(), QStringLiteral("PO-%1").arg(id, 5, 10, QLatin1Char('0')));
    QCOMPARE(got.currency, QStringLiteral("TWD")); // the supplier's currency
    QCOMPARE(got.status, OrderStatus::Draft);
    QCOMPARE(got.lines.size(), 2);
    QCOMPARE(got.total(), qint64(3600 + 750));
    QCOMPARE(got.lines.at(1).description, QStringLiteral("Milk, Case 6 x 1 L (M6)"));

    got.lines.removeLast();
    got.note = QStringLiteral("Back door please");
    orders.update(got);
    QCOMPARE(orders.get(id).lines.size(), 1);

    orders.markSent(id);
    QCOMPARE(orders.get(id).status, OrderStatus::Sent);
    QVERIFY_EXCEPTION_THROWN(orders.update(orders.get(id)), Error);
    QVERIFY_EXCEPTION_THROWN(orders.removeDraft(id), Error);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("UPDATE purchase_order_lines SET packs = 1")),
                             DatabaseError);
    QCOMPARE(orders.list(m_farm, true).size(), 1);

    orders.cancel(id);
    QCOMPARE(orders.get(id).status, OrderStatus::Cancelled);
    QCOMPARE(orders.list(m_farm, true).size(), 0);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("UPDATE purchase_orders SET status = 'sent'")),
                             DatabaseError);

    const qint64 draft = orders.create(order);
    orders.removeDraft(draft);
    QVERIFY_EXCEPTION_THROWN(orders.get(draft), Error);
}

void TestPurchasing::orderRules()
{
    OrderService &orders = s().orders();
    PurchaseOrder order;
    order.supplierId = m_farm;
    order.orderDate = today();
    QVERIFY_EXCEPTION_THROWN(orders.create(order), Error); // no lines
    OrderLine line;
    line.itemId = m_globalMilk; // another supplier's item
    line.packs = kPack;
    order.lines << line;
    QVERIFY_EXCEPTION_THROWN(orders.create(order), Error);
    order.lines.first().itemId = m_farmMilk;
    order.lines << order.lines.first(); // the same item twice
    QVERIFY_EXCEPTION_THROWN(orders.create(order), Error);
    order.lines.removeLast();
    order.lines.first().packs = 0;
    QVERIFY_EXCEPTION_THROWN(orders.create(order), Error);
    order.lines.first().packs = kPack;
    order.expectedDate = today().addDays(-1);
    QVERIFY_EXCEPTION_THROWN(orders.create(order), Error);
    order.expectedDate = QDate();
    QVERIFY(orders.create(order) > 0);
}

void TestPurchasing::orderHtml()
{
    PurchaseOrder order;
    order.supplierId = m_farm;
    order.orderDate = today();
    order.note = QStringLiteral("<b>urgent</b> & cold");
    OrderLine line;
    line.itemId = m_farmMilk;
    line.packs = 2 * kPack;
    line.price = 300;
    order.lines << line;
    const qint64 id = s().orders().create(order);
    const QString html = s().orders().html(id);
    QVERIFY(html.contains(QStringLiteral("Golden Dragon")));
    QVERIFY(html.contains(QStringLiteral("1 Main St<br>Taipei")));
    QVERIFY(html.contains(QStringLiteral("Fresh Farm")));
    QVERIFY(html.contains(QStringLiteral("Milk, Case 6 x 1 L (M6)")));
    QVERIFY(html.contains(QStringLiteral("TWD 600")));
    // Text typed by the manager can't become formatting (NFR-6).
    QVERIFY(html.contains(QStringLiteral("&lt;b&gt;urgent&lt;/b&gt; &amp; cold")));
    QVERIFY(!html.contains(QStringLiteral("<b>urgent")));
}

void TestPurchasing::ordersFromLowStock()
{
    Ingredient milk = s().ingredients().get(m_milk);
    milk.supplierId = m_farm;
    milk.reorderLevel = 10 * kLitre;
    milk.reorderQuantity = 20 * kLitre;
    s().ingredients().update(milk);
    Ingredient flour = s().ingredients().get(m_flour);
    flour.reorderLevel = 5 * kKg; // low, but no preferred supplier
    s().ingredients().update(flour);
    SupplierItem item = s().suppliers().item(m_farmMilk);
    item.hasPrice = true;
    item.lastPrice = 450;
    item.lastCurrency = QStringLiteral("TWD");
    s().suppliers().updateItem(item);

    const OrderService::FromLowStock made = s().orders().createFromLowStock();
    QCOMPARE(made.orders.size(), 1);
    QCOMPARE(made.skipped, QStringList() << QStringLiteral("Flour"));
    const PurchaseOrder order = s().orders().get(made.orders.first());
    QCOMPARE(order.supplierId, m_farm);
    QCOMPARE(order.status, OrderStatus::Draft);
    QCOMPARE(order.lines.size(), 1);
    QCOMPARE(order.lines.first().packs, 4 * kPack); // 20 L in cases of 6 L: 4 whole cases
    QCOMPARE(order.lines.first().price, qint64(450));
}

// --- Deliveries ---

void TestPurchasing::directDelivery()
{
    ReceiptInput input = delivery(m_farm, today().addDays(-10));
    input.invoiceNumber = QStringLiteral("FF-1001");
    addLine(&input, m_farmMilk, 2 * kPack, 300);  // 2 cases at 300: 600
    addLine(&input, m_farmFlour, 1 * kPack, 900); // 1 bag at 900: 900
    input.discount = 150;
    input.charges = 100; // delivery

    const ReceiptCalc calc = s().receipts().calculate(input);
    QCOMPARE(calc.subtotal, qint64(1500));
    QCOMPARE(calc.total, qint64(1450));
    QCOMPARE(calc.totalHome, qint64(1450));
    QCOMPARE(calc.lines.at(0).discountShare, qint64(60));
    QCOMPARE(calc.lines.at(0).chargeShare, qint64(40));
    QCOMPARE(calc.lines.at(0).net, qint64(580));
    QCOMPARE(calc.lines.at(1).net, qint64(870));
    QCOMPARE(calc.lines.at(0).quantity, 12 * kLitre);
    QCOMPARE(calc.dueDate, input.invoiceDate.addDays(30));

    const qint64 id = s().receipts().post(input);
    const Receipt r = s().receipts().get(id);
    QCOMPARE(r.number(), QStringLiteral("GR-%1").arg(id, 5, 10, QLatin1Char('0')));
    QCOMPARE(r.total, qint64(1450));
    QCOMPARE(r.lines.size(), 2);
    QCOMPARE(r.lines.at(0).costHome, qint64(580));
    QCOMPARE(r.dueDate, input.invoiceDate.addDays(30));

    // The stock and its value, and the catalogue's last price.
    QCOMPARE(s().ingredients().get(m_milk).onHand, 12 * kLitre);
    QCOMPARE(s().ingredients().get(m_milk).stockValue, qint64(580));
    QCOMPARE(s().ingredients().get(m_flour).stockValue, qint64(870));
    const SupplierItem milk = s().suppliers().item(m_farmMilk);
    QVERIFY(milk.hasPrice);
    QCOMPARE(milk.lastPrice, qint64(300));
    QCOMPARE(milk.lastPriceDate, input.date);

    MovementFilter filter;
    filter.kinds << MovementKind::Receipt;
    QCOMPARE(s().stock().movements(filter).size(), 2);
    QVERIFY(s().stock().movements(filter).first().note.contains(QStringLiteral("Fresh Farm")));
    QCOMPARE(s().audit().recent(1).at(0).action, QString::fromLatin1(audit::ReceiptPosted));
    QCOMPARE(s().receipts().list().size(), 1);
}

void TestPurchasing::foreignDelivery()
{
    ReceiptInput input = delivery(m_global, today().addDays(-5), QStringLiteral("USD"));
    input.rate = rate("32.5"); // the rate the bank charged, not the rate list's 32
    addLine(&input, m_globalMilk, 1 * kPack, 3000); // USD 30.00
    const qint64 id = s().receipts().post(input, true);
    const Receipt r = s().receipts().get(id);
    QCOMPARE(r.currency, QStringLiteral("USD"));
    QCOMPARE(r.total, qint64(3000));
    QCOMPARE(r.totalHome, qint64(975));
    QCOMPARE(r.dueDate, input.invoiceDate.addDays(14));
    QCOMPARE(s().ingredients().get(m_milk).stockValue, qint64(975));
    // FR-C6: the rate was saved to the list as asked.
    ExchangeRate saved;
    QVERIFY(s().currencies().rateOn(QStringLiteral("USD"), input.date, &saved));
    QCOMPARE(saved.rate, rate("32.5"));
    QCOMPARE(saved.date, input.date);
    QCOMPARE(s().suppliers().item(m_globalMilk).lastPriceHome, qint64(975));

    // Without a rate a foreign delivery is refused.
    ReceiptInput noRate = delivery(m_global, today(), QStringLiteral("USD"));
    addLine(&noRate, m_globalMilk, 1 * kPack, 3000);
    QVERIFY_EXCEPTION_THROWN(s().receipts().calculate(noRate), Error);
}

void TestPurchasing::deliveryAgainstOrder()
{
    OrderService &orders = s().orders();
    PurchaseOrder order;
    order.supplierId = m_farm;
    order.orderDate = today().addDays(-7);
    OrderLine flour;
    flour.itemId = m_farmFlour;
    flour.packs = 4 * kPack;
    flour.price = 900;
    OrderLine milk;
    milk.itemId = m_farmMilk;
    milk.packs = 2 * kPack;
    milk.price = 300;
    order.lines << flour << milk;
    const qint64 orderId = orders.create(order);

    ReceiptInput first = delivery(m_farm, today().addDays(-5));
    first.orderId = orderId;
    const PurchaseOrder draft = orders.get(orderId);
    addLine(&first, m_farmFlour, 2 * kPack, 900, draft.lines.at(0).id);
    QVERIFY_EXCEPTION_THROWN(s().receipts().post(first), Error); // a draft must be sent first
    orders.markSent(orderId);
    s().receipts().post(first);
    PurchaseOrder sent = orders.get(orderId);
    QCOMPARE(sent.status, OrderStatus::PartlyReceived);
    QCOMPARE(sent.lines.at(0).received, 2 * kPack);
    QCOMPARE(sent.lines.at(0).outstanding(), 2 * kPack);

    ReceiptInput second = delivery(m_farm, today().addDays(-4));
    second.orderId = orderId;
    addLine(&second, m_farmFlour, 2 * kPack, 900, sent.lines.at(0).id);
    addLine(&second, m_farmMilk, 2 * kPack, 300, sent.lines.at(1).id);
    const qint64 secondId = s().receipts().post(second);
    QCOMPARE(orders.get(orderId).status, OrderStatus::Received);
    QVERIFY_EXCEPTION_THROWN(orders.cancel(orderId), Error);

    // Reversing the second delivery reopens the order.
    s().receipts().reverse(secondId, QStringLiteral("wrong price"));
    const PurchaseOrder reopened = orders.get(orderId);
    QCOMPARE(reopened.status, OrderStatus::PartlyReceived);
    QCOMPARE(reopened.lines.at(0).received, 2 * kPack);
    QCOMPARE(reopened.lines.at(1).received, qint64(0));

    // A line must belong to the order it says.
    ReceiptInput wrong = delivery(m_farm, today().addDays(-3));
    wrong.orderId = orderId;
    addLine(&wrong, m_farmMilk, kPack, 300, reopened.lines.at(0).id); // the flour line
    QVERIFY_EXCEPTION_THROWN(s().receipts().calculate(wrong), Error);
}

void TestPurchasing::deliveryRules()
{
    ReceiptService &receipts = s().receipts();
    ReceiptInput input = delivery(m_farm, today());
    QVERIFY_EXCEPTION_THROWN(receipts.calculate(input), Error); // no lines
    addLine(&input, m_farmMilk, kPack, 300);
    input.discount = 301;
    QVERIFY_EXCEPTION_THROWN(receipts.calculate(input), Error); // more discount than the lines
    input.discount = 0;
    input.lines.first().itemId = m_globalMilk;
    QVERIFY_EXCEPTION_THROWN(receipts.calculate(input), Error); // another supplier's item
    input.lines.first().itemId = m_farmMilk;
    input.lines.first().packs = 0;
    QVERIFY_EXCEPTION_THROWN(receipts.calculate(input), Error);
    input.lines.first().packs = kPack;
    input.date = today().addDays(1);
    input.invoiceDate = input.date;
    QVERIFY_EXCEPTION_THROWN(receipts.post(input), Error); // in the future
    input.date = today();
    input.invoiceDate = today();

    // A stock count closes the date for deliveries too.
    const qint64 count = s().counts().create(today(), CountScope::All, 0, QString());
    s().counts().post(count);
    QVERIFY_EXCEPTION_THROWN(receipts.post(input), Error);
    QVERIFY(receipts.list().isEmpty());
}

void TestPurchasing::priceAlerts()
{
    ReceiptService &receipts = s().receipts();
    ReceiptInput first = delivery(m_farm, today().addDays(-10));
    addLine(&first, m_farmMilk, kPack, 300);
    const ReceiptCalc firstCalc = receipts.calculate(first);
    QVERIFY(!firstCalc.lines.first().hasPriceChange); // nothing to compare with
    receipts.post(first);

    // +10% is more than the 5% threshold.
    ReceiptInput second = delivery(m_farm, today().addDays(-5));
    addLine(&second, m_farmMilk, kPack, 330);
    const ReceiptCalc calc = receipts.calculate(second);
    QVERIFY(calc.lines.first().hasPriceChange);
    QCOMPARE(calc.lines.first().priceChange, qint64(1000));
    QVERIFY(calc.lines.first().alert);
    const qint64 secondId = receipts.post(second);
    QCOMPARE(receipts.get(secondId).lines.first().priceChange, qint64(1000));

    // +3% is not, and a price from another supplier is compared only with that supplier.
    ReceiptInput third = delivery(m_farm, today().addDays(-2));
    addLine(&third, m_farmMilk, kPack, 340);
    QVERIFY(!receipts.calculate(third).lines.first().alert);
    receipts.post(third);
    ReceiptInput other = delivery(m_global, today().addDays(-2), QStringLiteral("USD"));
    other.rate = rate("32");
    addLine(&other, m_globalMilk, kPack, 100);
    QVERIFY(!receipts.calculate(other).lines.first().hasPriceChange);

    QCOMPARE(receipts.priceChanges(today().addDays(-30), today()).size(), 1);
    QCOMPARE(receipts.priceChanges(today().addDays(-30), today(), false).size(), 2);
    QCOMPARE(receipts.priceChanges(today().addDays(-30), today()).first().ingredientName, QStringLiteral("Milk"));

    // The threshold is a setting.
    s().settings().setPriceAlertBasisPoints(200);
    QCOMPARE(receipts.priceChanges(today().addDays(-30), today()).size(), 2);
    QVERIFY_EXCEPTION_THROWN(s().settings().setPriceAlertBasisPoints(0), Error);
}

void TestPurchasing::reverseDelivery()
{
    ReceiptService &receipts = s().receipts();
    ReceiptInput first = delivery(m_farm, today().addDays(-6));
    addLine(&first, m_farmMilk, kPack, 300);
    receipts.post(first);
    ReceiptInput second = delivery(m_farm, today().addDays(-3));
    addLine(&second, m_farmMilk, kPack, 360);
    addLine(&second, m_farmFlour, kPack, 900);
    const qint64 id = receipts.post(second);
    QCOMPARE(s().suppliers().item(m_farmMilk).lastPrice, qint64(360));

    QVERIFY_EXCEPTION_THROWN(receipts.reverse(id, QStringLiteral("  ")), Error); // a reason is needed
    QString why;
    QVERIFY(receipts.canReverse(id, &why));
    receipts.reverse(id, QStringLiteral("Typed the wrong price"));
    const Receipt r = receipts.get(id);
    QVERIFY(r.reversed);
    QCOMPARE(r.reversalReason, QStringLiteral("Typed the wrong price"));
    // Exactly undone: back to the first delivery alone, and its price.
    QCOMPARE(s().ingredients().get(m_milk).onHand, 6 * kLitre);
    QCOMPARE(s().ingredients().get(m_milk).stockValue, qint64(300));
    QCOMPARE(s().ingredients().get(m_flour).onHand, qint64(0));
    QCOMPARE(s().ingredients().get(m_flour).stockValue, qint64(0));
    QCOMPARE(s().suppliers().item(m_farmMilk).lastPrice, qint64(300));
    QVERIFY_EXCEPTION_THROWN(receipts.reverse(id, QStringLiteral("again")), Error);
    QCOMPARE(s().audit().recent(1).at(0).action, QString::fromLatin1(audit::ReceiptReversed));

    // Not once some of its stock has been used: enter the correction first.
    const qint64 firstId = receipts.list().last().id;
    s().stock().takeOut(m_milk, today(), MovementKind::StaffMeal, kLitre, 0, QString());
    QVERIFY(!receipts.canReverse(firstId, &why));
    QVERIFY(why.contains(QStringLiteral("already been used")));

    // Not once its date is closed by a count.
    const qint64 count = s().counts().create(today().addDays(-1), CountScope::All, 0, QString());
    s().counts().post(count);
    QVERIFY(!receipts.canReverse(firstId, &why));
    QVERIFY(why.contains(QStringLiteral("closed")));
}

void TestPurchasing::deliveriesAreProtected()
{
    ReceiptInput input = delivery(m_farm, today());
    addLine(&input, m_farmMilk, kPack, 300);
    const qint64 id = s().receipts().post(input);
    Database &db = s().database();
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("UPDATE receipts SET total = 1, subtotal = 1")), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("DELETE FROM receipts")), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("UPDATE receipt_lines SET price = 1")), DatabaseError);
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("DELETE FROM receipt_lines")), DatabaseError);
    // A delivery movement must name its delivery line.
    QVERIFY_EXCEPTION_THROWN(execSql(db, QStringLiteral("INSERT INTO stock_movements (ingredient_id, business_date, kind, "
                                                        "quantity, value, created_at) VALUES (%1, '%2', 'receipt', "
                                                        "1000, 0, 'x')")
                                             .arg(m_milk)
                                             .arg(toDateText(today()))),
                             DatabaseError);
    QCOMPARE(s().receipts().get(id).total, qint64(300));
}

// --- Returns ---

void TestPurchasing::returns()
{
    ReceiptService &receipts = s().receipts();
    ReceiptInput input = delivery(m_farm, today().addDays(-5));
    addLine(&input, m_farmMilk, 2 * kPack, 300);
    addLine(&input, m_farmFlour, kPack, 900);
    input.discount = 150;
    input.charges = 100;
    const qint64 receiptId = receipts.post(input);
    const ReceiptLine flourLine = receipts.get(receiptId).lines.at(1); // 25 kg, net 870

    // The credit is the quantity at the price actually paid.
    QCOMPARE(receipts.defaultCredit(flourLine.id, 5 * kKg), qint64(174));

    ReturnInput ret;
    ret.receiptLineId = flourLine.id;
    ret.date = today().addDays(-6);
    ret.quantity = 5 * kKg;
    ret.reason = QStringLiteral("Bag torn");
    QVERIFY_EXCEPTION_THROWN(receipts.postReturn(ret), Error); // before the delivery
    ret.date = today();
    ret.reason.clear();
    QVERIFY_EXCEPTION_THROWN(receipts.postReturn(ret), Error); // no reason
    ret.reason = QStringLiteral("Bag torn");
    ret.quantity = 26 * kKg;
    QVERIFY_EXCEPTION_THROWN(receipts.postReturn(ret), Error); // more than was delivered
    ret.quantity = 5 * kKg;
    const qint64 returnId = receipts.postReturn(ret);

    const SupplierReturn x = receipts.getReturn(returnId);
    QCOMPARE(x.credit, qint64(174));
    QCOMPARE(x.creditHome, qint64(174));
    QCOMPARE(x.supplierName, QStringLiteral("Fresh Farm"));
    QCOMPARE(s().ingredients().get(m_flour).onHand, 20 * kKg);
    QCOMPARE(s().ingredients().get(m_flour).stockValue, qint64(696)); // 870 - 174 at the average cost
    QCOMPARE(receipts.get(receiptId).credited, qint64(174));
    QCOMPARE(receipts.get(receiptId).lines.at(1).returned, 5 * kKg);
    QCOMPARE(receipts.returns(m_farm).size(), 1);

    // Only what is left can be returned, and a delivery with returns can't be reversed.
    ret.quantity = 21 * kKg;
    QVERIFY_EXCEPTION_THROWN(receipts.postReturn(ret), Error);
    QString why;
    QVERIFY(!receipts.canReverse(receiptId, &why));

    // Reversing the return puts everything back exactly.
    receipts.reverseReturn(returnId);
    QVERIFY(receipts.getReturn(returnId).reversed);
    QCOMPARE(s().ingredients().get(m_flour).onHand, 25 * kKg);
    QCOMPARE(s().ingredients().get(m_flour).stockValue, qint64(870));
    QCOMPARE(receipts.get(receiptId).credited, qint64(0));
    QVERIFY_EXCEPTION_THROWN(receipts.reverseReturn(returnId), Error);
    QVERIFY(receipts.canReverse(receiptId, &why));

    // A chosen credit can't be more than was paid.
    ret.quantity = kKg;
    ret.credit = 871;
    QVERIFY_EXCEPTION_THROWN(receipts.postReturn(ret), Error);
    ret.credit = 50;
    QCOMPARE(receipts.getReturn(receipts.postReturn(ret)).credit, qint64(50));
}

void TestPurchasing::currencyFixedOnceUsed()
{
    CurrencyService &c = s().currencies();
    QVERIFY(c.canChangeCodeAndDecimals(QStringLiteral("USD")));
    ReceiptInput input = delivery(m_global, today(), QStringLiteral("USD"));
    input.rate = rate("32");
    addLine(&input, m_globalMilk, kPack, 3000);
    s().receipts().post(input);
    QVERIFY(!c.canChangeCodeAndDecimals(QStringLiteral("USD")));
    QVERIFY_EXCEPTION_THROWN(c.update(QStringLiteral("USD"), Currency(QStringLiteral("USD"), QStringLiteral("US dollar"),
                                                                       QStringLiteral("$"), 3)),
                             Error);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("UPDATE currencies SET decimals = 3 WHERE code = 'USD'")),
                             DatabaseError);
}

QTEST_GUILESS_MAIN(TestPurchasing)
#include "tst_purchasing.moc"
