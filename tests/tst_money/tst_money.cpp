// Exact arithmetic: rounding, parsing and formatting of money, quantities and rates (NFR-3).

#include "decimal.h"
#include "error.h"
#include "money.h"
#include "units.h"

#include <QtTest>

#include <limits>

using namespace rm;

namespace {
const qint64 kMax = std::numeric_limits<qint64>::max();
const qint64 kMin = std::numeric_limits<qint64>::min();

Currency twd()
{
    return Currency(QStringLiteral("TWD"), QStringLiteral("New Taiwan dollar"), QStringLiteral("NT$"), 0);
}
Currency usd()
{
    return Currency(QStringLiteral("USD"), QStringLiteral("US dollar"), QStringLiteral("$"), 2);
}
Currency kwd()
{
    return Currency(QStringLiteral("KWD"), QStringLiteral("Kuwaiti dinar"), QStringLiteral("KD"), 3);
}
} // namespace

class TestMoney : public QObject
{
    Q_OBJECT

private slots:
    void mulDivRounding_data();
    void mulDivRounding();
    void mulDivScaling();
    void mulDivLimits();
    void checkedArithmetic();
    void allocation();
    void priceChange();

    void parseScaled_data();
    void parseScaled();
    void formatScaled_data();
    void formatScaled();

    void money();
    void rates();
    void conversions();
    void currencyValidation();

    void parseQuantity_data();
    void parseQuantity();
    void formatQuantity();
};

void TestMoney::mulDivRounding_data()
{
    QTest::addColumn<qint64>("a");
    QTest::addColumn<qint64>("b");
    QTest::addColumn<qint64>("c");
    QTest::addColumn<qint64>("expected");

    QTest::newRow("exact") << qint64(6) << qint64(1) << qint64(3) << qint64(2);
    QTest::newRow("2.5 rounds up") << qint64(5) << qint64(1) << qint64(2) << qint64(3);
    QTest::newRow("-2.5 rounds away from zero") << qint64(-5) << qint64(1) << qint64(2) << qint64(-3);
    QTest::newRow("0.5") << qint64(1) << qint64(1) << qint64(2) << qint64(1);
    QTest::newRow("-0.5") << qint64(-1) << qint64(1) << qint64(2) << qint64(-1);
    QTest::newRow("1.33 down") << qint64(4) << qint64(1) << qint64(3) << qint64(1);
    QTest::newRow("1.67 up") << qint64(5) << qint64(1) << qint64(3) << qint64(2);
    QTest::newRow("-1.33") << qint64(-4) << qint64(1) << qint64(3) << qint64(-1);
    QTest::newRow("-1.67") << qint64(-5) << qint64(1) << qint64(3) << qint64(-2);
    QTest::newRow("negative divisor") << qint64(7) << qint64(1) << qint64(-2) << qint64(-4);
    QTest::newRow("both negative") << qint64(-7) << qint64(1) << qint64(-2) << qint64(4);
    QTest::newRow("0.4999") << qint64(4999) << qint64(1) << qint64(10000) << qint64(0);
    QTest::newRow("0.5000") << qint64(5000) << qint64(1) << qint64(10000) << qint64(1);
    QTest::newRow("zero") << qint64(0) << qint64(123) << qint64(-7) << qint64(0);
    QTest::newRow("big product") << kMax << kMax << kMax << kMax;
    QTest::newRow("min") << kMin << qint64(1) << qint64(1) << kMin;
    QTest::newRow("min * -1 / -1") << kMin << qint64(-1) << qint64(-1) << kMin;
}

void TestMoney::mulDivRounding()
{
    QFETCH(qint64, a);
    QFETCH(qint64, b);
    QFETCH(qint64, c);
    QFETCH(qint64, expected);
    QCOMPARE(mulDiv(a, b, c), expected);
    // Negating the amount negates the result (halves round away from zero).
    if (a != kMin && expected != kMin)
        QCOMPARE(mulDiv(-a, b, c), -expected);
}

void TestMoney::mulDivScaling()
{
    QCOMPARE(mulDiv(15, 1, 1, 2, 0), qint64(1500));
    QCOMPARE(mulDiv(15, 1, 1, 0, 1), qint64(2)); // 1.5 -> 2
    QCOMPARE(mulDiv(-15, 1, 1, 0, 1), qint64(-2));
    QCOMPARE(mulDiv(123456789, 1, 1, 0, 18), qint64(0));
    QCOMPARE(mulDiv(1, 1, 1, 18, 0), powerOf10(18));
}

void TestMoney::mulDivLimits()
{
    QVERIFY_EXCEPTION_THROWN(mulDiv(1, 1, 0), Error);
    QVERIFY_EXCEPTION_THROWN(mulDiv(kMax, 2, 1), Error);
    QVERIFY_EXCEPTION_THROWN(mulDiv(kMin, -1, 1), Error);
    QVERIFY_EXCEPTION_THROWN(mulDiv(kMax, kMax, 1), Error);
    QVERIFY_EXCEPTION_THROWN(mulDiv(1, 1, 1, 19, 0), Error);
    QVERIFY_EXCEPTION_THROWN(mulDiv(1, 1, 1, -1, 0), Error);
    QVERIFY_EXCEPTION_THROWN(mulDiv(kMax, kMax, 1, 18, 0), Error);
    QCOMPARE(mulDiv(kMax, 1, 1), kMax);
}

void TestMoney::checkedArithmetic()
{
    QCOMPARE(checkedAdd(2, 3), qint64(5));
    QVERIFY_EXCEPTION_THROWN(checkedAdd(kMax, 1), Error);
    QVERIFY_EXCEPTION_THROWN(checkedAdd(kMin, -1), Error);
    QCOMPARE(checkedMul(-4, 5), qint64(-20));
    QVERIFY_EXCEPTION_THROWN(checkedMul(kMax / 2 + 1, 2), Error);
}

void TestMoney::allocation()
{
    // The parts always add up to the total; rounding's leftover goes to the largest weight.
    QCOMPARE(allocate(100, QList<qint64>() << 1 << 1 << 1), QList<qint64>() << 34 << 33 << 33);
    QCOMPARE(allocate(150, QList<qint64>() << 600 << 900), QList<qint64>() << 60 << 90);
    QCOMPARE(allocate(10, QList<qint64>() << 1 << 5 << 2), QList<qint64>() << 1 << 6 << 3);
    QCOMPARE(allocate(10, QList<qint64>() << 0 << 0), QList<qint64>() << 10 << 0);
    QCOMPARE(allocate(0, QList<qint64>() << 3 << 7), QList<qint64>() << 0 << 0);
    QCOMPARE(allocate(-7, QList<qint64>() << 1 << 1), QList<qint64>() << -3 << -4);
    QCOMPARE(allocate(5, QList<qint64>()), QList<qint64>());
    for (qint64 total : { 1LL, 7LL, 99LL, 1000003LL }) {
        const QList<qint64> parts = allocate(total, QList<qint64>() << 3 << 3 << 3 << 1);
        qint64 sum = 0;
        for (qint64 p : parts)
            sum += p;
        QCOMPARE(sum, total);
    }
}

void TestMoney::priceChange()
{
    QCOMPARE(priceChangeBasisPoints(110, 1000, 100, 1000), qint64(1000));  // +10%
    QCOMPARE(priceChangeBasisPoints(90, 1000, 100, 1000), qint64(-1000));  // -10%
    QCOMPARE(priceChangeBasisPoints(100, 2000, 100, 1000), qint64(-5000)); // same price for twice as much
    QCOMPARE(priceChangeBasisPoints(340, 6000, 330, 6000), qint64(303));   // +3.03%
    QCOMPARE(priceChangeBasisPoints(100, 1000, 100, 1000), qint64(0));
    QVERIFY_EXCEPTION_THROWN(priceChangeBasisPoints(100, 1000, 0, 1000), Error);
}

void TestMoney::parseScaled_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("scale");
    QTest::addColumn<bool>("ok");
    QTest::addColumn<qint64>("expected");

    QTest::newRow("grouped") << "1,234.56" << 2 << true << qint64(123456);
    QTest::newRow("plain") << "1234.56" << 2 << true << qint64(123456);
    QTest::newRow("fewer decimals") << "0.5" << 2 << true << qint64(50);
    QTest::newRow("leading point") << ".5" << 2 << true << qint64(50);
    QTest::newRow("trailing point") << "5." << 2 << true << qint64(500);
    QTest::newRow("negative") << "-1" << 2 << true << qint64(-100);
    QTest::newRow("unicode minus") << QString(QChar(0x2212)) + "1.5" << 1 << true << qint64(-15);
    QTest::newRow("plus") << "+1" << 2 << true << qint64(100);
    QTest::newRow("spaces") << "  12  " << 2 << true << qint64(1200);
    QTest::newRow("full-width digits") << QString::fromUtf8("\xEF\xBC\x91\xEF\xBC\x92.\xEF\xBC\x95") << 2 << true
                                       << qint64(1250);
    QTest::newRow("zero scale") << "3900" << 0 << true << qint64(3900);
    QTest::newRow("max") << "9223372036854775807" << 0 << true << kMax;
    QTest::newRow("min") << "-9223372036854775808" << 0 << true << kMin;
    QTest::newRow("max scaled") << "92233720368547758.07" << 2 << true << kMax;
    QTest::newRow("rate") << "32.45" << 10 << true << qint64(324500000000LL);

    QTest::newRow("too many decimals") << "1.234" << 2 << false << qint64(0);
    QTest::newRow("decimals with scale 0") << "1.5" << 0 << false << qint64(0);
    QTest::newRow("empty") << "" << 2 << false << qint64(0);
    QTest::newRow("sign only") << "-" << 2 << false << qint64(0);
    QTest::newRow("point only") << "." << 2 << false << qint64(0);
    QTest::newRow("two points") << "1.2.3" << 2 << false << qint64(0);
    QTest::newRow("letters") << "12a" << 2 << false << qint64(0);
    QTest::newRow("leading comma") << ",5" << 2 << false << qint64(0);
    QTest::newRow("trailing comma") << "5," << 2 << false << qint64(0);
    QTest::newRow("comma in decimals") << "1.2,3" << 2 << false << qint64(0);
    QTest::newRow("too big") << "9223372036854775808" << 0 << false << qint64(0);
    QTest::newRow("too big scaled") << "92233720368547758.08" << 2 << false << qint64(0);
    QTest::newRow("huge") << "99999999999999999999999999999999999999" << 0 << false << qint64(0);
    QTest::newRow("scientific") << "1e5" << 0 << false << qint64(0);
}

void TestMoney::parseScaled()
{
    QFETCH(QString, text);
    QFETCH(int, scale);
    QFETCH(bool, ok);
    QFETCH(qint64, expected);
    qint64 value = -42;
    QCOMPARE(rm::parseScaled(text, scale, &value), ok);
    if (ok)
        QCOMPARE(value, expected);
}

void TestMoney::formatScaled_data()
{
    QTest::addColumn<qint64>("value");
    QTest::addColumn<int>("scale");
    QTest::addColumn<int>("minDecimals");
    QTest::addColumn<QString>("expected");

    QTest::newRow("money") << qint64(123456) << 2 << 2 << "1,234.56";
    QTest::newRow("cents") << qint64(50) << 2 << 2 << "0.50";
    QTest::newRow("negative cents") << qint64(-5) << 2 << 2 << "-0.05";
    QTest::newRow("whole") << qint64(3900) << 0 << 0 << "3,900";
    QTest::newRow("trimmed") << qint64(1500) << 3 << 0 << "1.5";
    QTest::newRow("trimmed to whole") << qint64(1000) << 3 << 0 << "1";
    QTest::newRow("zero") << qint64(0) << 2 << 2 << "0.00";
    QTest::newRow("millions") << qint64(1234567890) << 0 << 0 << "1,234,567,890";
    QTest::newRow("min") << kMin << 0 << 0 << "-9,223,372,036,854,775,808";
    QTest::newRow("rate") << qint64(324500000000LL) << 10 << 0 << "32.45";
}

void TestMoney::formatScaled()
{
    QFETCH(qint64, value);
    QFETCH(int, scale);
    QFETCH(int, minDecimals);
    QFETCH(QString, expected);
    QCOMPARE(rm::formatScaled(value, scale, minDecimals), expected);
    QCOMPARE(rm::formatScaled(value, scale, minDecimals, false), QString(expected).remove(QLatin1Char(',')));

    // What is formatted parses back to the same value.
    qint64 back = 0;
    QVERIFY(rm::parseScaled(expected, scale, &back));
    QCOMPARE(back, value);
}

void TestMoney::money()
{
    QCOMPARE(formatMoney(3900, twd()), QStringLiteral("NT$ 3,900"));
    QCOMPARE(formatMoney(12000, usd(), MoneyLabel::Code), QStringLiteral("USD 120.00"));
    QCOMPARE(formatMoney(-1999, usd()), QStringLiteral("$ -19.99"));
    QCOMPARE(formatAmount(1234567, kwd()), QStringLiteral("1,234.567"));

    qint64 minor = 0;
    QVERIFY(parseMoney(QStringLiteral("120.50"), usd(), &minor));
    QCOMPARE(minor, qint64(12050));
    QVERIFY(parseMoney(QStringLiteral("3,900"), twd(), &minor));
    QCOMPARE(minor, qint64(3900));
    QVERIFY(!parseMoney(QStringLiteral("3,900.5"), twd(), &minor));
    QVERIFY(!parseMoney(QStringLiteral("1.001"), usd(), &minor));
}

void TestMoney::rates()
{
    qint64 rate = 0;
    QVERIFY(parseRate(QStringLiteral("32.45"), &rate));
    QCOMPARE(rate, qint64(324500000000LL));
    QCOMPARE(formatRate(rate), QStringLiteral("32.45"));
    QVERIFY(parseRate(QStringLiteral("0.0000000001"), &rate));
    QCOMPARE(rate, qint64(1));
    QVERIFY(!parseRate(QStringLiteral("0.00000000001"), &rate));
    QVERIFY(!parseRate(QStringLiteral("0"), &rate));
    QVERIFY(!parseRate(QStringLiteral("-1"), &rate));
    QVERIFY(!parseRate(QString(), &rate));
}

void TestMoney::conversions()
{
    qint64 rate = 0;
    QVERIFY(parseRate(QStringLiteral("32.45"), &rate));

    // USD 120.00 at 32.45 = NT$ 3,894
    QCOMPARE(toHome(12000, usd(), rate, twd()), qint64(3894));
    QCOMPARE(fromHome(3894, twd(), rate, usd()), qint64(12000));
    // With a two-decimal home currency the cents are kept: 3,894.00
    Currency twd2 = twd();
    twd2.decimals = 2;
    QCOMPARE(toHome(12000, usd(), rate, twd2), qint64(389400));
    // Small amounts round half away from zero: 0.01 * 32.45 = 0.3245 -> 0, 0.02 -> 0.649 -> 1
    QCOMPARE(toHome(1, usd(), rate, twd()), qint64(0));
    QCOMPARE(toHome(2, usd(), rate, twd()), qint64(1));
    QCOMPARE(toHome(-2, usd(), rate, twd()), qint64(-1));
    // A rate of exactly 0.5 gives a half: USD 0.01 -> 0.005 USD-home cents
    qint64 half = 0;
    QVERIFY(parseRate(QStringLiteral("0.5"), &half));
    QCOMPARE(toHome(1, usd(), half, usd()), qint64(1));
    QCOMPARE(toHome(-1, usd(), half, usd()), qint64(-1));
    // Three-decimal currency to zero-decimal home: KWD 1.000 at 105.3 = 105.3 -> 105
    qint64 kwdRate = 0;
    QVERIFY(parseRate(QStringLiteral("105.3"), &kwdRate));
    QCOMPARE(toHome(1000, kwd(), kwdRate, twd()), qint64(105));
    QCOMPARE(fromHome(105, twd(), kwdRate, kwd()), qint64(997)); // 105 / 105.3 = 0.99715 -> 0.997
}

void TestMoney::currencyValidation()
{
    Currency c(QStringLiteral(" twd "), QStringLiteral(" New Taiwan dollar "), QStringLiteral(" NT$ "), 0);
    validateCurrency(&c);
    QCOMPARE(c.code, QStringLiteral("TWD"));
    QCOMPARE(c.name, QStringLiteral("New Taiwan dollar"));
    QCOMPARE(c.symbol, QStringLiteral("NT$"));

    Currency badCode(QStringLiteral("TW"), QStringLiteral("x"), QStringLiteral("x"), 0);
    QVERIFY_EXCEPTION_THROWN(validateCurrency(&badCode), Error);
    Currency digits(QStringLiteral("T1D"), QStringLiteral("x"), QStringLiteral("x"), 0);
    QVERIFY_EXCEPTION_THROWN(validateCurrency(&digits), Error);
    Currency noName(QStringLiteral("TWD"), QString(), QStringLiteral("x"), 0);
    QVERIFY_EXCEPTION_THROWN(validateCurrency(&noName), Error);
    Currency noSymbol(QStringLiteral("TWD"), QStringLiteral("x"), QStringLiteral("  "), 0);
    QVERIFY_EXCEPTION_THROWN(validateCurrency(&noSymbol), Error);
    Currency decimals(QStringLiteral("TWD"), QStringLiteral("x"), QStringLiteral("x"), 4);
    QVERIFY_EXCEPTION_THROWN(validateCurrency(&decimals), Error);
}

void TestMoney::parseQuantity_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("base");
    QTest::addColumn<QString>("defaultUnit");
    QTest::addColumn<bool>("ok");
    QTest::addColumn<qint64>("expected");

    const int g = int(BaseUnit::Gram);
    const int ml = int(BaseUnit::Millilitre);
    const int pcs = int(BaseUnit::Piece);
    QTest::newRow("kg") << "1.5 kg" << g << "g" << true << qint64(1500000);
    QTest::newRow("kg no space") << "1.5kg" << g << "g" << true << qint64(1500000);
    QTest::newRow("kilos") << "2 Kilos" << g << "g" << true << qint64(2000000);
    QTest::newRow("default g") << "250" << g << "g" << true << qint64(250000);
    QTest::newRow("default kg") << "250" << g << "kg" << true << qint64(250000000);
    QTest::newRow("thousandth of a gram") << "0.001 g" << g << "g" << true << qint64(1);
    QTest::newRow("micro kg") << "0.000001 kg" << g << "g" << true << qint64(1);
    QTest::newRow("litres") << "2 L" << ml << "ml" << true << qint64(2000000);
    QTest::newRow("lower l") << "0.75l" << ml << "ml" << true << qint64(750000);
    QTest::newRow("ml") << "330 ml" << ml << "L" << true << qint64(330000);
    QTest::newRow("pieces") << "3 pcs" << pcs << "pcs" << true << qint64(3000);
    QTest::newRow("half piece") << "0.5" << pcs << "pcs" << true << qint64(500);
    QTest::newRow("grouped") << "1,250 g" << g << "g" << true << qint64(1250000);

    QTest::newRow("kg for ml") << "1 kg" << ml << "ml" << false << qint64(0);
    QTest::newRow("L for g") << "1 L" << g << "g" << false << qint64(0);
    QTest::newRow("too precise") << "0.0001 g" << g << "g" << false << qint64(0);
    QTest::newRow("too precise kg") << "0.0000001 kg" << g << "g" << false << qint64(0);
    QTest::newRow("negative") << "-1 g" << g << "g" << false << qint64(0);
    QTest::newRow("unknown unit") << "3 cups" << ml << "ml" << false << qint64(0);
    QTest::newRow("unit only") << "kg" << g << "g" << false << qint64(0);
    QTest::newRow("empty") << "" << g << "g" << false << qint64(0);
}

void TestMoney::parseQuantity()
{
    QFETCH(QString, text);
    QFETCH(int, base);
    QFETCH(QString, defaultUnit);
    QFETCH(bool, ok);
    QFETCH(qint64, expected);

    Unit unit;
    QVERIFY(findUnit(BaseUnit(base), defaultUnit, &unit));
    qint64 value = -42;
    QCOMPARE(rm::parseQuantity(text, BaseUnit(base), unit, &value), ok);
    if (ok)
        QCOMPARE(value, expected);
}

void TestMoney::formatQuantity()
{
    Unit kg, g, litre;
    QVERIFY(findUnit(BaseUnit::Gram, QStringLiteral("kg"), &kg));
    QVERIFY(findUnit(BaseUnit::Gram, QStringLiteral("g"), &g));
    QVERIFY(findUnit(BaseUnit::Millilitre, QStringLiteral("l"), &litre));
    QCOMPARE(litre.symbol, QStringLiteral("L"));
    QCOMPARE(rm::formatQuantity(1500000, kg), QStringLiteral("1.5 kg"));
    QCOMPARE(rm::formatQuantity(250000, g), QStringLiteral("250 g"));
    QCOMPARE(rm::formatQuantity(1, g), QStringLiteral("0.001 g"));
    QCOMPARE(rm::formatQuantity(2000000, litre, false), QStringLiteral("2"));
    QCOMPARE(rm::formatQuantity(-1250000, kg), QStringLiteral("-1.25 kg"));

    QCOMPARE(unitsFor(BaseUnit::Gram).size(), 2);
    QCOMPARE(unitsFor(BaseUnit::Piece).size(), 1);
    QCOMPARE(baseUnit(BaseUnit::Millilitre).symbol, QStringLiteral("ml"));
    Unit none;
    QVERIFY(!findUnit(BaseUnit::Piece, QStringLiteral("kg"), &none));
}

QTEST_GUILESS_MAIN(TestMoney)
#include "tst_money.moc"
