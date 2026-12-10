// Build step 11: the second currency (section 15.3).

#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "error.h"
#include "menu.h"
#include "reports.h"
#include "sales.h"
#include "services.h"
#include "testsupport.h"
#include "texts.h"

#include <QScopedPointer>
#include <QTemporaryDir>
#include <QtTest>

using namespace rm;
using namespace rm::test;

namespace {

qint64 rate(const char *text)
{
    qint64 value = 0;
    parseRate(QString::fromLatin1(text), &value);
    return value;
}

Currency yuan()
{
    for (const Currency &c : commonCurrencies()) {
        if (c.code == QLatin1String("CNY"))
            return c;
    }
    return Currency(QStringLiteral("CNY"), QStringLiteral("Chinese yuan"), QString::fromUtf8("\xC2\xA5"), 2);
}

} // namespace

class TestTwoCurrencies : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void noSecondCurrency();
    void chooseSecondCurrency();
    void showInBoth();
    void dishPricesInBoth();
    void secondCurrencyFixedOncePricesSet();
    void reportsInBoth();
    void fixedCurrencies();
    void fixedCurrenciesKeepSecond();
    void threeCurrencies();

private:
    Services &s() { return *m_services; }
    QDate today() const { return localToday(m_clock); }

    QScopedPointer<QTemporaryDir> m_dir;
    FakeClock m_clock;
    QScopedPointer<Services> m_services;
};

void TestTwoCurrencies::initTestCase()
{
    useFastPasswordHashing();
}

void TestTwoCurrencies::init()
{
    m_dir.reset(new QTemporaryDir);
    m_clock = FakeClock();
    m_services.reset(new Services(m_dir->path(), m_clock));
    AccountService::NewAccount account;
    account.restaurantName = QStringLiteral("Golden Dragon");
    account.homeCurrency = commonCurrencies().first(); // TWD, no decimals
    account.username = QStringLiteral("manager");
    account.password = QStringLiteral("dumplings 42");
    account.passwordAgain = account.password;
    s().account().createAccount(account);
    s().currencies().add(yuan());
}

void TestTwoCurrencies::cleanup()
{
    m_services.reset();
    m_dir.reset();
}

void TestTwoCurrencies::noSecondCurrency()
{
    QVERIFY(!s().currencies().second().isValid());
    // Without a second currency, amounts look as they always did.
    QCOMPARE(s().currencies().both(3900), QStringLiteral("NT$ 3,900"));
    QCOMPARE(s().currencies().bothNative(150, 3500, 0), QStringLiteral("NT$ 150"));
    qint64 b = 0;
    QVERIFY(!s().currencies().toSecond(100, today(), &b));
}

void TestTwoCurrencies::chooseSecondCurrency()
{
    QVERIFY_EXCEPTION_THROWN(s().currencies().setSecond(QStringLiteral("TWD")), Error); // the home currency
    QVERIFY_EXCEPTION_THROWN(s().currencies().setSecond(QStringLiteral("XYZ")), Error);
    s().currencies().add(Currency(QStringLiteral("USD"), QStringLiteral("US dollar"), QStringLiteral("$"), 2));
    s().currencies().setActive(QStringLiteral("USD"), false);
    QVERIFY_EXCEPTION_THROWN(s().currencies().setSecond(QStringLiteral("USD")), Error); // inactive
    s().currencies().setSecond(QStringLiteral("cny"));
    QCOMPARE(s().currencies().second().code, QStringLiteral("CNY"));
    // The second currency can't be deactivated while it is the second currency.
    QVERIFY_EXCEPTION_THROWN(s().currencies().setActive(QStringLiteral("CNY"), false), Error);
    // It can be changed, or cleared, until prices are set in it.
    QVERIFY(s().currencies().canChangeSecond());
    s().currencies().setSecond(QString());
    QVERIFY(!s().currencies().second().isValid());
}

void TestTwoCurrencies::showInBoth()
{
    s().currencies().setSecond(QStringLiteral("CNY"));
    // No rate yet.
    QCOMPARE(s().currencies().both(450), QString::fromUtf8("NT$ 450 | CN\xC2\xA5" " no rate"));
    // 1 CNY = 4.5 TWD from 10 days ago, and 5 TWD from yesterday.
    s().currencies().saveRate(QStringLiteral("CNY"), today().addDays(-10), rate("4.5"));
    QCOMPARE(s().currencies().both(450), QString::fromUtf8("NT$ 450 | CN\xC2\xA5" " 100.00"));
    s().currencies().saveRate(QStringLiteral("CNY"), today().addDays(-1), rate("5"));
    // An amount is shown at the rate of its own day: the latest on or before it.
    QCOMPARE(s().currencies().both(450), QString::fromUtf8("NT$ 450 | CN\xC2\xA5" " 90.00"));
    QCOMPARE(s().currencies().both(450, today().addDays(-5)), QString::fromUtf8("NT$ 450 | CN\xC2\xA5" " 100.00"));
    QCOMPARE(s().currencies().both(450, today().addDays(-20)), QString::fromUtf8("NT$ 450 | CN\xC2\xA5" " no rate"));
    qint64 b = 0;
    QVERIFY(s().currencies().toSecond(-450, today(), &b));
    QCOMPARE(b, -9000LL);
    // Amounts recorded in both are shown as they were recorded.
    QCOMPARE(s().currencies().bothNative(150, 3500, 0), QString::fromUtf8("NT$ 150 | CN\xC2\xA5" " 35.00"));
}

void TestTwoCurrencies::dishPricesInBoth()
{
    s().currencies().setSecond(QStringLiteral("CNY"));
    Dish d;
    d.name = QStringLiteral("Fried rice");
    d.categoryId = s().menu().categories().at(1).id;
    d.price = 150;
    d.priceB = 3500; // CNY 35.00
    const qint64 id = s().menu().createDish(d);
    QCOMPARE(s().menu().dish(id).priceB, 3500LL);
    Dish changed = s().menu().dish(id);
    changed.priceB = 3800;
    s().menu().updateDish(changed);
    QCOMPARE(s().menu().dish(id).priceB, 3800LL);
    QVERIFY(s().audit().recent(1).first().details.contains(QStringLiteral("CNY")));
    changed.priceB = -1;
    QVERIFY_EXCEPTION_THROWN(s().menu().updateDish(changed), Error);
}

void TestTwoCurrencies::secondCurrencyFixedOncePricesSet()
{
    s().currencies().setSecond(QStringLiteral("CNY"));
    Dish d;
    d.name = QStringLiteral("Tea");
    d.categoryId = s().menu().categories().at(3).id;
    d.price = 40;
    d.priceB = 900;
    s().menu().createDish(d);
    QVERIFY(!s().currencies().canChangeSecond());
    s().currencies().add(Currency(QStringLiteral("USD"), QStringLiteral("US dollar"), QStringLiteral("$"), 2));
    QVERIFY_EXCEPTION_THROWN(s().currencies().setSecond(QStringLiteral("USD")), Error);
    QVERIFY_EXCEPTION_THROWN(s().currencies().setSecond(QString()), Error);
    // Its decimal places can't change either: the prices are in its minor units.
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("UPDATE currencies SET decimals = 0 WHERE code = 'CNY'")),
                             DatabaseError);
}

void TestTwoCurrencies::reportsInBoth()
{
    s().currencies().setSecond(QStringLiteral("CNY"));
    s().currencies().saveRate(QStringLiteral("CNY"), today().addDays(-30), rate("4.5"));
    s().currencies().saveRate(QStringLiteral("CNY"), today().addDays(-3), rate("5"));
    Dish d;
    d.name = QStringLiteral("Tea");
    d.categoryId = s().menu().categories().at(3).id;
    d.price = 45;
    d.priceB = 1000;
    const qint64 tea = s().menu().createDish(d);
    SalesDayInput day;
    day.date = today().addDays(-5);
    SalesLineInput line;
    line.dishId = tea;
    line.quantity = 10;
    line.unitPrice = 45;
    day.lines << line;
    s().sales().save(day);

    // A report is in the home currency, or in the one chosen, converted at the rate of the period's last day.
    ReportOptions o;
    o.period.from = today().addDays(-6);
    o.period.to = today().addDays(-4);
    Report r = s().reports().run(ReportId::SalesSummary, o);
    QCOMPARE(r.sections.first().rows.last().at(5), QStringLiteral("NT$ 450"));
    o.currency = 1;
    r = s().reports().run(ReportId::SalesSummary, o);
    QCOMPARE(r.sections.first().rows.last().at(5), QString::fromUtf8("CN\xC2\xA5" " 100.00"));
    QCOMPARE(r.chart.unit, QString::fromUtf8("CN\xC2\xA5"));
    QCOMPARE(r.chart.decimals, 2);
    QCOMPARE(r.chart.series.first().at(1), 10000LL); // the day of the sales, 5 days ago
    QVERIFY(r.notes.join(QLatin1Char(' ')).contains(QStringLiteral("Amounts are shown in Chinese yuan")));
    o.period.to = today();
    r = s().reports().run(ReportId::SalesSummary, o);
    QCOMPARE(r.sections.first().rows.last().at(5), QString::fromUtf8("CN\xC2\xA5" " 90.00"));
    // Without a rate the amounts say so.
    o.period.from = today().addDays(-40);
    o.period.to = today().addDays(-35);
    r = s().reports().run(ReportId::SalesSummary, o);
    QCOMPARE(r.sections.first().rows.last().at(5), QString::fromUtf8("CN\xC2\xA5" " no rate"));
    // A third currency that isn't set shows the home currency.
    o.currency = 2;
    r = s().reports().run(ReportId::SalesSummary, o);
    QCOMPARE(r.sections.first().rows.last().at(5), QStringLiteral("NT$ 0"));
}

// 2026-12-10: the three fixed currencies, 内货, 外货1 and 外货2.
void TestTwoCurrencies::fixedCurrencies()
{
    CurrencyService &c = s().currencies();
    c.ensureFixedCurrencies();
    QCOMPARE(c.home().code, QStringLiteral("TWD"));
    QCOMPARE(c.home().name, T("currencies.fixed_home_name"));
    QCOMPARE(c.home().symbol, T("currencies.fixed_home_symbol"));
    QCOMPARE(c.second().code, QStringLiteral("USD"));
    QCOMPARE(c.second().name, T("currencies.fixed_first_name"));
    QCOMPARE(c.second().symbol, QStringLiteral("$"));
    QCOMPARE(c.third().code, QStringLiteral("CNY"));
    QCOMPARE(c.third().name, T("currencies.fixed_second_name"));
    QCOMPARE(c.third().symbol, QStringLiteral("RMB"));
    QCOMPARE(c.place(QStringLiteral("CNY")), 2);
    QCOMPARE(c.atPlace(1).code, QStringLiteral("USD"));
    // The home symbol, in Chinese, follows the amount.
    QCOMPARE(formatMoney(450, c.home()), QStringLiteral("450") + T("currencies.fixed_home_symbol"));
    QCOMPARE(c.bothNative(450, 1500, 10000), QStringLiteral("450") + T("currencies.fixed_home_symbol")
                                                 + QStringLiteral(" | $ 15.00 | RMB 100.00"));
    // Once they are set, nothing changes, even a name changed since.
    Currency renamed = c.second();
    renamed.name = QStringLiteral("Dollars");
    c.update(renamed.code, renamed);
    c.ensureFixedCurrencies();
    QCOMPARE(c.second().name, QStringLiteral("Dollars"));
    // The third is fixed like the second once prices are set in it.
    Dish d;
    d.name = QStringLiteral("Tea");
    d.categoryId = s().menu().categories().at(3).id;
    d.price = 40;
    d.priceC = 900;
    s().menu().createDish(d);
    QVERIFY(!c.canChangeThird());
    QVERIFY(c.canChangeSecond());
    QVERIFY_EXCEPTION_THROWN(c.setThird(QString()), Error);
    QVERIFY_EXCEPTION_THROWN(execSql(s().database(), QStringLiteral("UPDATE currencies SET decimals = 0 WHERE code = 'CNY'")),
                             DatabaseError);
}

void TestTwoCurrencies::fixedCurrenciesKeepSecond()
{
    // A restaurant that chose yuan as its second currency in version 2 keeps it there, as 外货1.
    CurrencyService &c = s().currencies();
    c.setSecond(QStringLiteral("CNY"));
    c.ensureFixedCurrencies();
    QCOMPARE(c.second().code, QStringLiteral("CNY"));
    QCOMPARE(c.second().name, T("currencies.fixed_first_name"));
    QCOMPARE(c.second().symbol, QStringLiteral("RMB"));
    QCOMPARE(c.third().code, QStringLiteral("USD"));
    QCOMPARE(c.third().name, T("currencies.fixed_second_name"));
    QCOMPARE(c.third().symbol, QStringLiteral("$"));
}

void TestTwoCurrencies::threeCurrencies()
{
    CurrencyService &c = s().currencies();
    c.ensureFixedCurrencies();
    // 1 dollar = NT$ 32, 1 yuan = NT$ 4.5.
    c.saveRate(QStringLiteral("USD"), today().addDays(-1), rate("32"));
    c.saveRate(QStringLiteral("CNY"), today().addDays(-1), rate("4.5"));
    QCOMPARE(c.both(450), QStringLiteral("450") + T("currencies.fixed_home_symbol")
                              + QStringLiteral(" | $ 14.06 | RMB 100.00"));
    qint64 value = 0;
    QVERIFY(c.convertToHome(1000, c.second(), today(), &value)); // $ 10.00
    QCOMPARE(value, 320LL);
    QVERIFY(c.convertFromHome(320, c.third(), today(), &value));
    QCOMPARE(value, 7111LL); // RMB 71.11
    QVERIFY(!c.convertFromHome(320, c.third(), today().addDays(-5), &value));

    // Dishes have a price in each.
    Dish d;
    d.name = QStringLiteral("Fried rice");
    d.categoryId = s().menu().categories().at(1).id;
    d.price = 150;
    d.priceB = 500;
    d.priceC = 3500;
    const qint64 rice = s().menu().createDish(d);
    QCOMPARE(s().menu().dish(rice).priceC, 3500LL);
    QVERIFY_EXCEPTION_THROWN(c.setThird(QStringLiteral("EUR")), Error);
}

QTEST_GUILESS_MAIN(TestTwoCurrencies)
#include "tst_twocurrencies.moc"
