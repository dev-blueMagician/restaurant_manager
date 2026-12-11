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
    if (m_homeKnown)
        return true;
    return scalar(m_db, QStringLiteral("SELECT count(*) FROM currencies WHERE is_home = 1")).toInt() > 0;
}

Currency CurrencyService::home() const
{
    if (m_homeKnown)
        return m_homeCache;
    Query query(m_db, QStringLiteral("SELECT code, name, symbol, decimals FROM currencies WHERE is_home = 1"));
    query.exec();
    if (!query.next())
        throw Error(T("currencies.home_currency_hasn_t_been"));
    m_homeCache = readCurrency(query);
    m_homeKnown = true;
    return m_homeCache;
}

Currency CurrencyService::atPlace(int place) const
{
    if (place == 0)
        return hasHome() ? home() : Currency();
    if (place == 1)
        return second();
    if (place == 2)
        return third();
    return Currency();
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
    clearCache();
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
    clearCache();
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
    clearCache();
}

void CurrencyService::setActive(const QString &code, bool active)
{
    const Currency current = find(code);
    if (!current.isValid())
        throw Error(T("currencies.there_is_no_currency").arg(code));
    if (!active && home().code == current.code)
        throw Error(T("currencies.home_currency_can_t_be"));
    if (!active && second().code == current.code)
        throw Error(T("currencies.second_cant_be_deactivated"));
    clearCache();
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
    clearCache();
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
    clearCache();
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
    // By name, as the currencies are shown: "1 外货1 = 32.45 内货".
    const Currency c = find(code);
    return T("currencies.1").arg(c.isValid() ? c.name : code, formatRate(rate), home().name);
}

// --- The second currency ---

void CurrencyService::clearCache() const
{
    m_homeKnown = false;
    m_secondKnown = false;
    m_thirdKnown = false;
    m_rateDate[0] = QDate();
    m_rateDate[1] = QDate();
}

Currency CurrencyService::second() const
{
    if (!m_secondKnown) {
        const QString code =
            scalar(m_db, QStringLiteral("SELECT coalesce((SELECT value FROM settings WHERE key = 'second_currency'), '')"))
                .toString();
        m_secondCache = code.isEmpty() ? Currency() : find(code);
        m_secondKnown = true;
    }
    return m_secondCache;
}

Currency CurrencyService::third() const
{
    if (!m_thirdKnown) {
        const QString code =
            scalar(m_db, QStringLiteral("SELECT coalesce((SELECT value FROM settings WHERE key = 'third_currency'), '')"))
                .toString();
        m_thirdCache = code.isEmpty() ? Currency() : find(code);
        m_thirdKnown = true;
    }
    return m_thirdCache;
}

bool CurrencyService::canChangeSecond() const
{
    return scalar(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM dishes WHERE price_b > 0) "
                                       "OR EXISTS (SELECT 1 FROM bills WHERE total_b > 0 OR paid_b > 0) "
                                       "OR EXISTS (SELECT 1 FROM customer_payments WHERE amount_b > 0)"))
               .toInt()
        == 0;
}

bool CurrencyService::canChangeThird() const
{
    return scalar(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM dishes WHERE price_c > 0) "
                                       "OR EXISTS (SELECT 1 FROM bills WHERE total_c > 0 OR paid_c > 0) "
                                       "OR EXISTS (SELECT 1 FROM customer_payments WHERE amount_c > 0)"))
               .toInt()
        == 0;
}

void CurrencyService::setForeign(const char *key, const QString &code, const Currency &current, const Currency &other)
{
    const QString clean = code.trimmed().toUpper();
    if (clean == current.code)
        return;
    const bool second = qstrcmp(key, "second_currency") == 0;
    if (!(second ? canChangeSecond() : canChangeThird()))
        throw Error(T("currencies.second_is_fixed").arg(current.code));
    if (!clean.isEmpty()) {
        const Currency chosen = find(clean);
        if (!chosen.isValid())
            throw Error(T("currencies.there_is_no_currency").arg(clean));
        if (chosen.code == home().code)
            throw Error(T("currencies.second_is_home"));
        if (other.isValid() && chosen.code == other.code)
            throw Error(T("currencies.foreign_twice"));
        bool active = false;
        for (const CurrencyInfo &info : list(false))
            active = active || info.currency.code == chosen.code;
        if (!active)
            throw Error(T("currencies.second_inactive").arg(chosen.code));
    }
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("INSERT OR REPLACE INTO settings (key, value) VALUES (:key, :code)"));
    q.bind(QStringLiteral(":key"), QString::fromLatin1(key));
    q.bind(QStringLiteral(":code"), clean);
    q.exec();
    m_audit.record(audit::SettingsChanged,
                   QStringLiteral("%1 currency: %2.")
                       .arg(second ? QStringLiteral("Second") : QStringLiteral("Third"),
                            clean.isEmpty() ? QStringLiteral("none") : clean));
    transaction.commit();
    clearCache();
}

void CurrencyService::setSecond(const QString &code)
{
    setForeign("second_currency", code, second(), third());
}

void CurrencyService::setThird(const QString &code)
{
    setForeign("third_currency", code, third(), second());
}

bool CurrencyService::rateFor(int which, const Currency &currency, const QDate &date, qint64 *rate) const
{
    const QDate day = date.isValid() ? date : localToday(m_clock);
    if (day != m_rateDate[which]) {
        ExchangeRate found;
        m_rateFound[which] = rateOn(currency.code, day, &found);
        m_rateCache[which] = m_rateFound[which] ? found.rate : 0;
        m_rateDate[which] = day;
    }
    *rate = m_rateCache[which];
    return m_rateFound[which];
}

bool CurrencyService::toSecond(qint64 homeMinor, const QDate &date, qint64 *secondMinor) const
{
    const Currency b = second();
    qint64 rate = 0;
    if (!b.isValid() || !rateFor(0, b, date, &rate))
        return false;
    *secondMinor = fromHome(homeMinor, home(), rate, b);
    return true;
}

bool CurrencyService::toThird(qint64 homeMinor, const QDate &date, qint64 *thirdMinor) const
{
    const Currency c = third();
    qint64 rate = 0;
    if (!c.isValid() || !rateFor(1, c, date, &rate))
        return false;
    *thirdMinor = fromHome(homeMinor, home(), rate, c);
    return true;
}

QList<Currency> CurrencyService::inUse() const
{
    QList<Currency> list;
    list << home();
    if (second().isValid())
        list << second();
    if (third().isValid())
        list << third();
    return list;
}

int CurrencyService::place(const QString &code) const
{
    if (hasHome() && code == home().code)
        return 0;
    if (second().isValid() && code == second().code)
        return 1;
    if (third().isValid() && code == third().code)
        return 2;
    return -1;
}

bool CurrencyService::convertFromHome(qint64 homeMinor, const Currency &to, const QDate &date, qint64 *minor) const
{
    const Currency h = home();
    if (to.code == h.code) {
        *minor = homeMinor;
        return true;
    }
    const int which = place(to.code);
    if (which == 1)
        return toSecond(homeMinor, date, minor);
    if (which == 2)
        return toThird(homeMinor, date, minor);
    ExchangeRate rate;
    if (!rateOn(to.code, date.isValid() ? date : localToday(m_clock), &rate))
        return false;
    *minor = fromHome(homeMinor, h, rate.rate, to);
    return true;
}

bool CurrencyService::convertToHome(qint64 minor, const Currency &from, const QDate &date, qint64 *homeMinor) const
{
    const Currency h = home();
    if (from.code == h.code) {
        *homeMinor = minor;
        return true;
    }
    qint64 rate = 0;
    const int which = place(from.code);
    if (which == 1 || which == 2) {
        if (!rateFor(which - 1, from, date, &rate))
            return false;
    } else {
        ExchangeRate found;
        if (!rateOn(from.code, date.isValid() ? date : localToday(m_clock), &found))
            return false;
        rate = found.rate;
    }
    *homeMinor = toHome(minor, from, rate, h);
    return true;
}

QString CurrencyService::both(qint64 homeMinor, const QDate &date) const
{
    QString text = formatMoney(homeMinor, home());
    const Currency foreign[2] = { second(), third() };
    for (int i = 0; i < 2; ++i) {
        if (!foreign[i].isValid())
            continue;
        qint64 value = 0;
        const bool ok = i == 0 ? toSecond(homeMinor, date, &value) : toThird(homeMinor, date, &value);
        text += QStringLiteral(" | ")
            + (ok ? formatMoney(value, foreign[i])
                  : T("currencies.no_rate").arg(foreign[i].symbol.isEmpty() ? foreign[i].code : foreign[i].symbol));
    }
    return text;
}

QString CurrencyService::bothNative(qint64 homeMinor, qint64 secondMinor, qint64 thirdMinor) const
{
    QString text = formatMoney(homeMinor, home());
    const Currency b = second();
    if (b.isValid())
        text += QStringLiteral(" | ") + formatMoney(secondMinor, b);
    const Currency c = third();
    if (c.isValid())
        text += QStringLiteral(" | ") + formatMoney(thirdMinor, c);
    return text;
}

void CurrencyService::ensureFixedCurrencies()
{
    if (!hasHome() || (second().isValid() && third().isValid()))
        return;
    Transaction transaction(m_db);
    const Currency h = home();
    Currency renamed = h;
    renamed.name = T("currencies.fixed_home_name");
    renamed.symbol = T("currencies.fixed_home_symbol");
    update(h.code, renamed);
    // US dollars and Chinese yuan; another code if one of them is the home currency.
    auto prepare = [&](const QString &code, const QString &instead, const QString &symbol) {
        const QString use = code == h.code ? instead : code;
        if (!find(use).isValid())
            add(Currency(use, use, symbol, 2));
        else
            setActive(use, true);
        return use;
    };
    const QString dollars = prepare(QStringLiteral("USD"), QStringLiteral("FXA"), T("currencies.fixed_first_symbol"));
    const QString yuan = prepare(QStringLiteral("CNY"), QStringLiteral("FXB"), T("currencies.fixed_second_symbol"));
    // A second currency chosen in version 2 stays the second.
    if (!second().isValid())
        setSecond(third().code == dollars ? yuan : dollars);
    if (!third().isValid())
        setThird(second().code == yuan ? dollars : yuan);
    // Named by their place; dollars and yuan get their symbols, any other keeps its own.
    auto name = [&](const Currency &c, const QString &fixedName) {
        Currency changed = c;
        changed.name = fixedName;
        if (c.code == dollars)
            changed.symbol = T("currencies.fixed_first_symbol");
        else if (c.code == yuan)
            changed.symbol = T("currencies.fixed_second_symbol");
        update(c.code, changed);
    };
    name(second(), T("currencies.fixed_first_name"));
    name(third(), T("currencies.fixed_second_name"));
    transaction.commit();
    clearCache();
}

} // namespace rm

