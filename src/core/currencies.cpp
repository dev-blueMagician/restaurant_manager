#include "currencies.h"

#include "db/database.h"
#include "error.h"

namespace rm {

QList<Currency> commonCurrencies()
{
    // Symbols outside ASCII are written as UTF-8 escapes so the source file stays plain ASCII.
    QList<Currency> list;
    list << Currency(QStringLiteral("TWD"), QCoreApplication::translate("Currency", "New Taiwan dollar"),
                     QStringLiteral("NT$"), 0)
         << Currency(QStringLiteral("USD"), QCoreApplication::translate("Currency", "US dollar"), QStringLiteral("$"), 2)
         << Currency(QStringLiteral("EUR"), QCoreApplication::translate("Currency", "Euro"),
                     QString::fromUtf8("\xE2\x82\xAC"), 2)
         << Currency(QStringLiteral("GBP"), QCoreApplication::translate("Currency", "Pound sterling"),
                     QString::fromUtf8("\xC2\xA3"), 2)
         << Currency(QStringLiteral("JPY"), QCoreApplication::translate("Currency", "Japanese yen"),
                     QString::fromUtf8("\xC2\xA5"), 0)
         << Currency(QStringLiteral("CNY"), QCoreApplication::translate("Currency", "Chinese yuan"),
                     QString::fromUtf8("CN\xC2\xA5"), 2)
         << Currency(QStringLiteral("HKD"), QCoreApplication::translate("Currency", "Hong Kong dollar"),
                     QStringLiteral("HK$"), 2)
         << Currency(QStringLiteral("MOP"), QCoreApplication::translate("Currency", "Macanese pataca"),
                     QStringLiteral("MOP$"), 2)
         << Currency(QStringLiteral("SGD"), QCoreApplication::translate("Currency", "Singapore dollar"),
                     QStringLiteral("S$"), 2)
         << Currency(QStringLiteral("MYR"), QCoreApplication::translate("Currency", "Malaysian ringgit"),
                     QStringLiteral("RM"), 2)
         << Currency(QStringLiteral("THB"), QCoreApplication::translate("Currency", "Thai baht"),
                     QString::fromUtf8("\xE0\xB8\xBF"), 2)
         << Currency(QStringLiteral("VND"), QCoreApplication::translate("Currency", "Vietnamese dong"),
                     QString::fromUtf8("\xE2\x82\xAB"), 0)
         << Currency(QStringLiteral("PHP"), QCoreApplication::translate("Currency", "Philippine peso"),
                     QString::fromUtf8("\xE2\x82\xB1"), 2)
         << Currency(QStringLiteral("IDR"), QCoreApplication::translate("Currency", "Indonesian rupiah"),
                     QStringLiteral("Rp"), 0)
         << Currency(QStringLiteral("KRW"), QCoreApplication::translate("Currency", "South Korean won"),
                     QString::fromUtf8("\xE2\x82\xA9"), 0)
         << Currency(QStringLiteral("INR"), QCoreApplication::translate("Currency", "Indian rupee"),
                     QString::fromUtf8("\xE2\x82\xB9"), 2)
         << Currency(QStringLiteral("AUD"), QCoreApplication::translate("Currency", "Australian dollar"),
                     QStringLiteral("A$"), 2)
         << Currency(QStringLiteral("NZD"), QCoreApplication::translate("Currency", "New Zealand dollar"),
                     QStringLiteral("NZ$"), 2)
         << Currency(QStringLiteral("CAD"), QCoreApplication::translate("Currency", "Canadian dollar"),
                     QStringLiteral("C$"), 2)
         << Currency(QStringLiteral("CHF"), QCoreApplication::translate("Currency", "Swiss franc"),
                     QStringLiteral("CHF"), 2);
    return list;
}

CurrencyService::CurrencyService(Database &db)
    : m_db(db)
{
}

bool CurrencyService::hasHome() const
{
    return scalar(m_db, QStringLiteral("SELECT count(*) FROM currencies WHERE is_home = 1")).toInt() > 0;
}

namespace {

Currency readCurrency(const Query &query)
{
    return Currency(query.text(0), query.text(1), query.text(2), int(query.int64(3)));
}

} // namespace

Currency CurrencyService::home() const
{
    Query query(m_db, QStringLiteral("SELECT code, name, symbol, decimals FROM currencies WHERE is_home = 1"));
    query.exec();
    if (!query.next())
        throw Error(tr("The home currency hasn't been chosen yet."));
    return readCurrency(query);
}

Currency CurrencyService::find(const QString &code) const
{
    Query query(m_db, QStringLiteral("SELECT code, name, symbol, decimals FROM currencies WHERE code = :code"));
    query.bind(QStringLiteral(":code"), code.trimmed().toUpper());
    query.exec();
    if (!query.next())
        return Currency(QString(), QString(), QString(), 0);
    return readCurrency(query);
}

} // namespace rm
