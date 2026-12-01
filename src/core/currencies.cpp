#include "currencies.h"
#include "texts.h"

#include "db/database.h"
#include "error.h"
#include "audit.h"
#include "clock.h"
#include "decimal.h"

namespace rm {

QList<Currency> commonCurrencies()
{
    // Symbols outside ASCII are written as UTF-8 escapes so the source file stays plain ASCII.
    QList<Currency> list;
    list << Currency(QStringLiteral("TWD"), T("currencies.new_taiwan_dollar"),
                     QStringLiteral("NT$"), 0)
         << Currency(QStringLiteral("USD"), T("currencies.us_dollar"), QStringLiteral("$"), 2)
         << Currency(QStringLiteral("EUR"), T("currencies.euro"),
                     QString::fromUtf8("\xE2\x82\xAC"), 2)
         << Currency(QStringLiteral("GBP"), T("currencies.pound_sterling"),
                     QString::fromUtf8("\xC2\xA3"), 2)
         << Currency(QStringLiteral("JPY"), T("currencies.japanese_yen"),
                     QString::fromUtf8("\xC2\xA5"), 0)
         << Currency(QStringLiteral("CNY"), T("currencies.chinese_yuan"),
                     QString::fromUtf8("CN\xC2\xA5"), 2)
         << Currency(QStringLiteral("HKD"), T("currencies.hong_kong_dollar"),
                     QStringLiteral("HK$"), 2)
         << Currency(QStringLiteral("MOP"), T("currencies.macanese_pataca"),
                     QStringLiteral("MOP$"), 2)
         << Currency(QStringLiteral("SGD"), T("currencies.singapore_dollar"),
                     QStringLiteral("S$"), 2)
         << Currency(QStringLiteral("MYR"), T("currencies.malaysian_ringgit"),
                     QStringLiteral("RM"), 2)
         << Currency(QStringLiteral("THB"), T("currencies.thai_baht"),
                     QString::fromUtf8("\xE0\xB8\xBF"), 2)
         << Currency(QStringLiteral("VND"), T("currencies.vietnamese_dong"),
                     QString::fromUtf8("\xE2\x82\xAB"), 0)
         << Currency(QStringLiteral("PHP"), T("currencies.philippine_peso"),
                     QString::fromUtf8("\xE2\x82\xB1"), 2)
         << Currency(QStringLiteral("IDR"), T("currencies.indonesian_rupiah"),
                     QStringLiteral("Rp"), 0)
         << Currency(QStringLiteral("KRW"), T("currencies.south_korean_won"),
                     QString::fromUtf8("\xE2\x82\xA9"), 0)
         << Currency(QStringLiteral("INR"), T("currencies.indian_rupee"),
                     QString::fromUtf8("\xE2\x82\xB9"), 2)
         << Currency(QStringLiteral("AUD"), T("currencies.australian_dollar"),
                     QStringLiteral("A$"), 2)
         << Currency(QStringLiteral("NZD"), T("currencies.new_zealand_dollar"),
                     QStringLiteral("NZ$"), 2)
         << Currency(QStringLiteral("CAD"), T("currencies.canadian_dollar"),
                     QStringLiteral("C$"), 2)
         << Currency(QStringLiteral("CHF"), T("currencies.swiss_franc"),
                     QStringLiteral("CHF"), 2);
    return list;
}

namespace {

Currency readCurrency(const Query &query)
{
    return Currency(query.text(0), query.text(1), query.text(2), int(query.int64(3)));
}

ExchangeRate readRate(const Query &query)
{
    ExchangeRate rate;
    rate.id = query.int64(0);
    rate.currency = query.text(1);
    rate.date = fromDateText(query.text(2));
    rate.rate = query.int64(3);
    return rate;
}

} // namespace

CurrencyService::CurrencyService(Database &db, AuditLog &audit, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_clock(clock)
{
}

bool CurrencyService::hasHome() const
{
    return scalar(m_db, QStringLiteral("SELECT count(*) FROM currencies WHERE is_home = 1")).toInt() > 0;
}

Currency CurrencyService::home() const
{
    Query query(m_db, QStringLiteral("SELECT code, name, symbol, decimals FROM currencies WHERE is_home = 1"));
    query.exec();
    if (!query.next())
        throw Error(T("currencies.home_currency_hasn_t_been"));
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

QList<CurrencyInfo> CurrencyService::list(bool includeInactive) const
{
    Query query(m_db, QStringLiteral("SELECT code, name, symbol, decimals, is_home, active FROM currencies "
                                     "ORDER BY is_home DESC, code"));
    query.exec();
    QList<CurrencyInfo> result;
    while (query.next()) {
        CurrencyInfo info;
        info.currency = readCurrency(query);
        info.home = query.int64(4) != 0;
        info.active = query.int64(5) != 0;
        if (!info.active && !includeInactive)
            continue;
        result << info;
    }
    const QDate farFuture(9999, 12, 31);
    for (CurrencyInfo &info : result) {
        if (!info.home)
            info.hasRate = rateOn(info.currency.code, farFuture, &info.latestRate);
    }
    return result;
}

void CurrencyService::add(const Currency &currency)
{
    Currency clean = currency;
    validateCurrency(&clean);
    if (find(clean.code).isValid())
        throw Error(T("currencies.is_already_in_list_of").arg(clean.code));

    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("INSERT INTO currencies (code, name, symbol, decimals, is_home, active, created_at) "
                                     "VALUES (:code, :name, :symbol, :decimals, 0, 1, :now)"));
    query.bind(QStringLiteral(":code"), clean.code);
    query.bind(QStringLiteral(":name"), clean.name);
    query.bind(QStringLiteral(":symbol"), clean.symbol);
    query.bind(QStringLiteral(":decimals"), clean.decimals);
    query.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    query.exec();
    m_audit.record(audit::CurrencyAdded, QStringLiteral("Added %1 (%2).").arg(clean.code, clean.name),
                   QStringLiteral("currency"));
    transaction.commit();
}

bool CurrencyService::anyMoneyRecorded() const
{
    // Stock value, deliveries, menu prices, sales, payments and expenses.
    return scalar(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM stock_movements) "
                                       "OR EXISTS (SELECT 1 FROM receipts) OR EXISTS (SELECT 1 FROM dishes) "
                                       "OR EXISTS (SELECT 1 FROM sales_days) OR EXISTS (SELECT 1 FROM payments) "
                                       "OR EXISTS (SELECT 1 FROM expenses)"))
               .toInt()
        != 0;
}

bool CurrencyService::moneyRecordedIn(const QString &code) const
{
    // Deliveries, orders, catalogue prices, payments and expenses in this currency.
    Query q(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM receipts WHERE currency = :a) "
                                 "OR EXISTS (SELECT 1 FROM purchase_orders WHERE currency = :b) "
                                 "OR EXISTS (SELECT 1 FROM supplier_items WHERE last_currency = :c) "
                                 "OR EXISTS (SELECT 1 FROM payments WHERE currency = :d) "
                                 "OR EXISTS (SELECT 1 FROM expenses WHERE currency = :e)"));
    const QString clean = code.trimmed().toUpper();
    q.bind(QStringLiteral(":a"), clean);
    q.bind(QStringLiteral(":b"), clean);
    q.bind(QStringLiteral(":c"), clean);
    q.bind(QStringLiteral(":d"), clean);
    q.bind(QStringLiteral(":e"), clean);
    q.exec();
    return q.next() && q.int64(0) != 0;
}

bool CurrencyService::canChangeCodeAndDecimals(const QString &code) const
{
    const Currency currency = find(code);
    if (!currency.isValid())
        return false;
    if (home().code == currency.code) {
        // Rates are stated in the home currency, so they would all be wrong after a change.
        const bool hasRates = scalar(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM exchange_rates)")).toInt() != 0;
        return !anyMoneyRecorded() && !hasRates;
    }
    return !moneyRecordedIn(currency.code);
}

void CurrencyService::update(const QString &code, const Currency &changed)
{
    const Currency current = find(code);
    if (!current.isValid())
        throw Error(T("currencies.there_is_no_currency").arg(code));
    Currency clean = changed;
    validateCurrency(&clean);
    const bool isHome = home().code == current.code;

    const bool codeChanged = clean.code != current.code;
    const bool decimalsChanged = clean.decimals != current.decimals;
    if (codeChanged && !isHome)
        throw Error(T("currencies.currency_s_code_can_t"));
    if ((codeChanged || decimalsChanged) && !canChangeCodeAndDecimals(current.code)) {
        if (isHome)
            throw Error(T("currencies.home_currency_s_code_and"));
        throw Error(T("currencies.decimal_places_of_can_t")
                        .arg(current.code));
    }
    if (codeChanged && find(clean.code).isValid())
        throw Error(T("currencies.is_already_in_list_of").arg(clean.code));
    if (!codeChanged && !decimalsChanged && clean.name == current.name && clean.symbol == current.symbol)
        return;

    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE currencies SET code = :new_code, name = :name, symbol = :symbol, "
                                     "decimals = :decimals WHERE code = :code"));
    query.bind(QStringLiteral(":new_code"), clean.code);
    query.bind(QStringLiteral(":name"), clean.name);
    query.bind(QStringLiteral(":symbol"), clean.symbol);
    query.bind(QStringLiteral(":decimals"), clean.decimals);
    query.bind(QStringLiteral(":code"), current.code);
    query.exec();
    m_audit.record(audit::CurrencyChanged,
                   QStringLiteral("%1 (%2, %3, %4 decimals) is now %5 (%6, %7, %8 decimals).")
                       .arg(current.code, current.name, current.symbol)
                       .arg(current.decimals)
                       .arg(clean.code, clean.name, clean.symbol)
                       .arg(clean.decimals),
                   QStringLiteral("currency"));
    transaction.commit();
}

void CurrencyService::setActive(const QString &code, bool active)
{
    const Currency current = find(code);
    if (!current.isValid())
        throw Error(T("currencies.there_is_no_currency").arg(code));
    if (!active && home().code == current.code)
        throw Error(T("currencies.home_currency_can_t_be"));
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE currencies SET active = :active WHERE code = :code AND active <> :same"));
    query.bind(QStringLiteral(":active"), active ? 1 : 0);
    query.bind(QStringLiteral(":code"), current.code);
    query.bind(QStringLiteral(":same"), active ? 1 : 0);
    query.exec();
    if (query.rowsAffected() > 0)
        m_audit.record(audit::CurrencyChanged,
                       QStringLiteral("%1 %2.").arg(current.code, active ? QStringLiteral("activated")
                                                                         : QStringLiteral("deactivated")),
                       QStringLiteral("currency"));
    transaction.commit();
}

void CurrencyService::checkForeign(const QString &code) const
{
    const Currency currency = find(code);
    if (!currency.isValid())
        throw Error(T("currencies.there_is_no_currency").arg(code));
    if (home().code == currency.code)
        throw Error(T("currencies.home_currency_has_no_exchange"));
}

QList<ExchangeRate> CurrencyService::rates(const QString &code) const
{
    Query query(m_db, QStringLiteral("SELECT id, currency, rate_date, rate FROM exchange_rates WHERE currency = :code "
                                     "ORDER BY rate_date DESC"));
    query.bind(QStringLiteral(":code"), code.trimmed().toUpper());
    query.exec();
    QList<ExchangeRate> result;
    while (query.next())
        result << readRate(query);
    return result;
}

void CurrencyService::saveRate(const QString &code, const QDate &date, qint64 rate)
{
    checkForeign(code);
    if (!date.isValid())
        throw Error(T("currencies.enter_date_of_rate"));
    if (rate <= 0)
        throw Error(T("currencies.rate_must_be_above_zero"));
    const QString cleanCode = code.trimmed().toUpper();

    Transaction transaction(m_db);
    Query existing(m_db,
                   QStringLiteral("SELECT id, rate FROM exchange_rates WHERE currency = :code AND rate_date = :date"));
    existing.bind(QStringLiteral(":code"), cleanCode);
    existing.bind(QStringLiteral(":date"), toDateText(date));
    existing.exec();
    if (existing.next()) {
        const qint64 id = existing.int64(0);
        const qint64 old = existing.int64(1);
        if (old != rate) {
            Query update(m_db, QStringLiteral("UPDATE exchange_rates SET rate = :rate WHERE id = :id"));
            update.bind(QStringLiteral(":rate"), rate);
            update.bind(QStringLiteral(":id"), id);
            update.exec();
            m_audit.record(audit::RateSaved,
                           QStringLiteral("%1 on %2 changed from %3 to %4.")
                               .arg(cleanCode, toDateText(date), formatRate(old), formatRate(rate)),
                           QStringLiteral("exchange_rate"), id);
        }
    } else {
        Query insert(m_db, QStringLiteral("INSERT INTO exchange_rates (currency, rate_date, rate, created_at) "
                                          "VALUES (:code, :date, :rate, :now)"));
        insert.bind(QStringLiteral(":code"), cleanCode);
        insert.bind(QStringLiteral(":date"), toDateText(date));
        insert.bind(QStringLiteral(":rate"), rate);
        insert.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
        insert.exec();
        m_audit.record(audit::RateSaved,
                       QStringLiteral("%1 on %2: %3.").arg(cleanCode, toDateText(date), formatRate(rate)),
                       QStringLiteral("exchange_rate"), insert.lastInsertId());
    }
    transaction.commit();
}

void CurrencyService::deleteRate(qint64 id)
{
    Query found(m_db, QStringLiteral("SELECT id, currency, rate_date, rate FROM exchange_rates WHERE id = :id"));
    found.bind(QStringLiteral(":id"), id);
    found.exec();
    if (!found.next())
        throw Error(T("currencies.that_rate_no_longer_exists"));
    const ExchangeRate rate = readRate(found);

    Transaction transaction(m_db);
    Query remove(m_db, QStringLiteral("DELETE FROM exchange_rates WHERE id = :id"));
    remove.bind(QStringLiteral(":id"), id);
    remove.exec();
    // Entries keep their own copy of the rate (FR-C4), so deleting a rate never changes recorded amounts.
    m_audit.record(audit::RateDeleted,
                   QStringLiteral("%1 on %2 (%3) deleted.")
                       .arg(rate.currency, toDateText(rate.date), formatRate(rate.rate)),
                   QStringLiteral("exchange_rate"), id);
    transaction.commit();
}

bool CurrencyService::rateOn(const QString &code, const QDate &date, ExchangeRate *rate) const
{
    Query query(m_db, QStringLiteral("SELECT id, currency, rate_date, rate FROM exchange_rates "
                                     "WHERE currency = :code AND rate_date <= :date "
                                     "ORDER BY rate_date DESC LIMIT 1"));
    query.bind(QStringLiteral(":code"), code.trimmed().toUpper());
    query.bind(QStringLiteral(":date"), toDateText(date));
    query.exec();
    if (!query.next())
        return false;
    *rate = readRate(query);
    return true;
}

QString CurrencyService::describeRate(const QString &code, qint64 rate) const
{
    return T("currencies.1").arg(code, formatRate(rate), home().code);
}

} // namespace rm

