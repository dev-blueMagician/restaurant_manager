#include "suppliers.h"

#include "audit.h"
#include "clock.h"
#include "currencies.h"
#include "db/database.h"
#include "decimal.h"
#include "error.h"
#include "ingredients.h"

#include <algorithm>

namespace rm {

namespace {

const char kSelectSupplier[] = "SELECT id, name, contact, phone, email, address, tax_number, currency, payment_terms, "
                               "coalesce(rating, 0), notes, active FROM suppliers ";

Supplier readSupplier(const Query &q)
{
    Supplier s;
    s.id = q.int64(0);
    s.name = q.text(1);
    s.contact = q.text(2);
    s.phone = q.text(3);
    s.email = q.text(4);
    s.address = q.text(5);
    s.taxNumber = q.text(6);
    s.currency = q.text(7);
    s.paymentTerms = int(q.int64(8));
    s.rating = int(q.int64(9));
    s.notes = q.text(10);
    s.active = q.int64(11) != 0;
    return s;
}

const char kSelectItem[] =
    "SELECT t.id, t.supplier_id, s.name, t.ingredient_id, i.name, i.base_unit, i.display_unit, t.code, t.name, t.pack, "
    "t.pack_size, t.last_price IS NOT NULL, coalesce(t.last_price, 0), coalesce(t.last_currency, ''), "
    "coalesce(t.last_price_home, 0), coalesce(t.last_price_date, ''), t.active "
    "FROM supplier_items t JOIN suppliers s ON s.id = t.supplier_id JOIN ingredients i ON i.id = t.ingredient_id ";

SupplierItem readItem(const Query &q)
{
    SupplierItem t;
    t.id = q.int64(0);
    t.supplierId = q.int64(1);
    t.supplierName = q.text(2);
    t.ingredientId = q.int64(3);
    t.ingredientName = q.text(4);
    const BaseUnit base = BaseUnit(q.int64(5));
    if (!findUnit(base, q.text(6), &t.unit))
        t.unit = baseUnit(base);
    t.code = q.text(7);
    t.name = q.text(8);
    t.pack = q.text(9);
    t.packSize = q.int64(10);
    t.hasPrice = q.int64(11) != 0;
    t.lastPrice = q.int64(12);
    t.lastCurrency = q.text(13);
    t.lastPriceHome = q.int64(14);
    t.lastPriceDate = fromDateText(q.text(15));
    t.active = q.int64(16) != 0;
    return t;
}

QString clip(const QString &text, int max)
{
    return text.trimmed().left(max);
}

} // namespace

QString SupplierItem::description() const
{
    QString text = name.isEmpty() ? ingredientName : name;
    if (!pack.isEmpty())
        text += QStringLiteral(", ") + pack;
    if (!code.isEmpty())
        text += QStringLiteral(" (%1)").arg(code);
    return text;
}

qint64 SupplierItem::homePricePerUnit() const
{
    if (!hasPrice || packSize <= 0)
        return 0;
    return mulDiv(lastPriceHome, powerOf10(kQuantityScale + unit.exponent), packSize);
}

SupplierService::SupplierService(Database &db, AuditLog &audit, CurrencyService &currencies,
                                 IngredientService &ingredients, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_currencies(currencies)
    , m_ingredients(ingredients)
    , m_clock(clock)
{
}

// --- Suppliers ---

QList<Supplier> SupplierService::list(bool includeInactive) const
{
    Query q(m_db, QString::fromLatin1(kSelectSupplier));
    q.exec();
    QList<Supplier> result;
    while (q.next()) {
        const Supplier s = readSupplier(q);
        if (s.active || includeInactive)
            result << s;
    }
    std::sort(result.begin(), result.end(),
              [](const Supplier &a, const Supplier &b) { return QString::localeAwareCompare(a.name, b.name) < 0; });
    return result;
}

Supplier SupplierService::get(qint64 id) const
{
    Query q(m_db, QString::fromLatin1(kSelectSupplier) + QStringLiteral("WHERE id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    if (!q.next())
        throw Error(tr("That supplier no longer exists."));
    return readSupplier(q);
}

void SupplierService::check(Supplier *s) const
{
    s->name = s->name.simplified();
    s->contact = clip(s->contact, 100);
    s->phone = clip(s->phone, 60);
    s->email = clip(s->email, 200);
    s->address = clip(s->address, 500);
    s->taxNumber = clip(s->taxNumber, 60);
    s->notes = clip(s->notes, 2000);
    s->currency = s->currency.trimmed().toUpper();
    if (s->name.isEmpty())
        throw Error(tr("Enter the supplier's name."));
    if (s->name.size() > 100)
        throw Error(tr("A supplier's name can have at most 100 characters."));
    for (const Supplier &other : list(true)) {
        if (other.id != s->id && other.name.compare(s->name, Qt::CaseInsensitive) == 0)
            throw Error(tr("There is already a supplier called \"%1\".").arg(other.name));
    }
    if (!s->email.isEmpty() && !s->email.contains(QLatin1Char('@')))
        throw Error(tr("The email address doesn't look right."));
    bool currencyOk = false;
    for (const CurrencyInfo &info : m_currencies.list(false)) {
        if (info.currency.code == s->currency)
            currencyOk = true;
    }
    if (!currencyOk)
        throw Error(tr("Choose the currency the supplier invoices in."));
    if (s->paymentTerms < 0 || s->paymentTerms > 365)
        throw Error(tr("Payment terms are from 0 to 365 days."));
    if (s->rating < 0 || s->rating > 5)
        throw Error(tr("The rating is from 1 to 5, or none."));
}

qint64 SupplierService::create(const Supplier &supplier)
{
    Supplier s = supplier;
    s.id = 0;
    check(&s);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("INSERT INTO suppliers (name, contact, phone, email, address, tax_number, currency, "
                                 "payment_terms, rating, notes, active, created_at) VALUES (:name, :contact, :phone, "
                                 ":email, :address, :tax, :currency, :terms, :rating, :notes, :active, :now)"));
    q.bind(QStringLiteral(":name"), s.name);
    q.bind(QStringLiteral(":contact"), s.contact);
    q.bind(QStringLiteral(":phone"), s.phone);
    q.bind(QStringLiteral(":email"), s.email);
    q.bind(QStringLiteral(":address"), s.address);
    q.bind(QStringLiteral(":tax"), s.taxNumber);
    q.bind(QStringLiteral(":currency"), s.currency);
    q.bind(QStringLiteral(":terms"), s.paymentTerms);
    q.bind(QStringLiteral(":rating"), s.rating == 0 ? nullInteger() : QVariant(s.rating));
    q.bind(QStringLiteral(":notes"), s.notes);
    q.bind(QStringLiteral(":active"), s.active ? 1 : 0);
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.exec();
    const qint64 id = q.lastInsertId();
    m_audit.record(audit::SupplierAdded, QStringLiteral("Added %1.").arg(s.name), QStringLiteral("supplier"), id);
    transaction.commit();
    return id;
}

void SupplierService::update(const Supplier &supplier)
{
    const Supplier old = get(supplier.id);
    Supplier s = supplier;
    check(&s);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE suppliers SET name = :name, contact = :contact, phone = :phone, email = :email, "
                                 "address = :address, tax_number = :tax, currency = :currency, payment_terms = :terms, "
                                 "rating = :rating, notes = :notes, active = :active WHERE id = :id"));
    q.bind(QStringLiteral(":name"), s.name);
    q.bind(QStringLiteral(":contact"), s.contact);
    q.bind(QStringLiteral(":phone"), s.phone);
    q.bind(QStringLiteral(":email"), s.email);
    q.bind(QStringLiteral(":address"), s.address);
    q.bind(QStringLiteral(":tax"), s.taxNumber);
    q.bind(QStringLiteral(":currency"), s.currency);
    q.bind(QStringLiteral(":terms"), s.paymentTerms);
    q.bind(QStringLiteral(":rating"), s.rating == 0 ? nullInteger() : QVariant(s.rating));
    q.bind(QStringLiteral(":notes"), s.notes);
    q.bind(QStringLiteral(":active"), s.active ? 1 : 0);
    q.bind(QStringLiteral(":id"), s.id);
    q.exec();
    m_audit.record(audit::SupplierChanged,
                   old.name == s.name ? QStringLiteral("Changed %1.").arg(s.name)
                                      : QStringLiteral("Changed %1, now called %2.").arg(old.name, s.name),
                   QStringLiteral("supplier"), s.id);
    transaction.commit();
}

void SupplierService::setActive(qint64 id, bool active)
{
    Supplier s = get(id);
    if (s.active == active)
        return;
    s.active = active;
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE suppliers SET active = :active WHERE id = :id"));
    q.bind(QStringLiteral(":active"), active ? 1 : 0);
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::SupplierChanged,
                   QStringLiteral("%1 %2.").arg(s.name, active ? QStringLiteral("activated") : QStringLiteral("deactivated")),
                   QStringLiteral("supplier"), id);
    transaction.commit();
}

bool SupplierService::isUsed(qint64 id) const
{
    Query q(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM supplier_items WHERE supplier_id = :a) "
                                 "OR EXISTS (SELECT 1 FROM purchase_orders WHERE supplier_id = :b) "
                                 "OR EXISTS (SELECT 1 FROM receipts WHERE supplier_id = :c) "
                                 "OR EXISTS (SELECT 1 FROM ingredients WHERE supplier_id = :d) "
                                 "OR EXISTS (SELECT 1 FROM payments WHERE supplier_id = :e) "
                                 "OR EXISTS (SELECT 1 FROM expenses WHERE supplier_id = :f)"));
    q.bind(QStringLiteral(":a"), id);
    q.bind(QStringLiteral(":b"), id);
    q.bind(QStringLiteral(":c"), id);
    q.bind(QStringLiteral(":d"), id);
    q.bind(QStringLiteral(":e"), id);
    q.bind(QStringLiteral(":f"), id);
    q.exec();
    return q.next() && q.int64(0) != 0;
}

void SupplierService::remove(qint64 id)
{
    const Supplier s = get(id);
    if (isUsed(id))
        throw Error(tr("%1 has been used, so it can only be deactivated.").arg(s.name));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("DELETE FROM suppliers WHERE id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::SupplierChanged, QStringLiteral("Deleted %1.").arg(s.name), QStringLiteral("supplier"), id);
    transaction.commit();
}

// --- Catalogue ---

QList<SupplierItem> SupplierService::readItems(const QString &where, qint64 id, bool includeInactive) const
{
    Query q(m_db, QString::fromLatin1(kSelectItem) + where);
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    QList<SupplierItem> result;
    while (q.next()) {
        const SupplierItem t = readItem(q);
        if (t.active || includeInactive)
            result << t;
    }
    std::sort(result.begin(), result.end(), [](const SupplierItem &a, const SupplierItem &b) {
        const int byName = QString::localeAwareCompare(a.description(), b.description());
        return byName != 0 ? byName < 0 : a.id < b.id;
    });
    return result;
}

QList<SupplierItem> SupplierService::items(qint64 supplierId, bool includeInactive) const
{
    return readItems(QStringLiteral("WHERE t.supplier_id = :id"), supplierId, includeInactive);
}

QList<SupplierItem> SupplierService::itemsForIngredient(qint64 ingredientId, bool includeInactive) const
{
    return readItems(QStringLiteral("WHERE t.ingredient_id = :id"), ingredientId, includeInactive);
}

SupplierItem SupplierService::item(qint64 id) const
{
    const QList<SupplierItem> found = readItems(QStringLiteral("WHERE t.id = :id"), id, true);
    if (found.isEmpty())
        throw Error(tr("That catalogue item no longer exists."));
    return found.first();
}

void SupplierService::checkItem(SupplierItem *t, const SupplierItem *old) const
{
    t->code = clip(t->code, 60);
    t->name = t->name.simplified().left(100);
    t->pack = t->pack.simplified().left(100);
    if (!old || old->supplierId != t->supplierId) {
        const Supplier s = get(t->supplierId);
        if (!s.active)
            throw Error(tr("%1 has been deactivated.").arg(s.name));
    }
    const Ingredient ingredient = m_ingredients.get(t->ingredientId);
    if ((!old || old->ingredientId != t->ingredientId) && !ingredient.active)
        throw Error(tr("%1 has been deactivated.").arg(ingredient.name));
    if (old && old->ingredientId != t->ingredientId && isItemUsed(old->id))
        throw Error(tr("This item has been ordered or delivered, so its ingredient can't change. Add a new item "
                       "instead."));
    if (t->packSize <= 0)
        throw Error(tr("Enter the pack size: how much of %1 one pack holds.").arg(ingredient.name));
    if (!t->code.isEmpty()) {
        for (const SupplierItem &other : items(t->supplierId, true)) {
            if (other.id != t->id && other.code.compare(t->code, Qt::CaseInsensitive) == 0)
                throw Error(tr("This supplier already has an item with the code %1.").arg(other.code));
        }
    }
    if (t->hasPrice) {
        t->lastCurrency = t->lastCurrency.trimmed().toUpper();
        if (t->lastPrice < 0)
            throw Error(tr("A price can't be below zero."));
        const Currency currency = m_currencies.find(t->lastCurrency);
        if (!currency.isValid())
            throw Error(tr("Choose the currency of the price."));
        const bool sameAsBefore = old && old->hasPrice && old->lastPrice == t->lastPrice
            && old->lastCurrency == t->lastCurrency;
        if (!sameAsBefore) {
            const Currency home = m_currencies.home();
            qint64 rate = kRateOne;
            if (currency.code != home.code) {
                ExchangeRate found;
                if (!m_currencies.rateOn(currency.code, localToday(m_clock), &found))
                    throw Error(tr("There is no exchange rate for %1 yet. Enter one in Settings, Currencies.")
                                    .arg(currency.code));
                rate = found.rate;
            }
            t->lastPriceHome = toHome(t->lastPrice, currency, rate, home);
            t->lastPriceDate = localToday(m_clock);
        } else {
            t->lastPriceHome = old->lastPriceHome;
            t->lastPriceDate = old->lastPriceDate;
        }
    }
}

qint64 SupplierService::addItem(const SupplierItem &item)
{
    SupplierItem t = item;
    t.id = 0;
    checkItem(&t, nullptr);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("INSERT INTO supplier_items (supplier_id, ingredient_id, code, name, pack, pack_size, "
                                 "last_price, last_currency, last_price_home, last_price_date, active, created_at) VALUES "
                                 "(:supplier, :ingredient, :code, :name, :pack, :size, :price, :currency, :home, :date, "
                                 ":active, :now)"));
    q.bind(QStringLiteral(":supplier"), t.supplierId);
    q.bind(QStringLiteral(":ingredient"), t.ingredientId);
    q.bind(QStringLiteral(":code"), t.code);
    q.bind(QStringLiteral(":name"), t.name);
    q.bind(QStringLiteral(":pack"), t.pack);
    q.bind(QStringLiteral(":size"), t.packSize);
    q.bind(QStringLiteral(":price"), t.hasPrice ? QVariant(t.lastPrice) : nullInteger());
    q.bind(QStringLiteral(":currency"), t.hasPrice ? QVariant(t.lastCurrency) : nullText());
    q.bind(QStringLiteral(":home"), t.hasPrice ? QVariant(t.lastPriceHome) : nullInteger());
    q.bind(QStringLiteral(":date"), t.hasPrice ? QVariant(toDateText(t.lastPriceDate)) : nullText());
    q.bind(QStringLiteral(":active"), t.active ? 1 : 0);
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.exec();
    const qint64 id = q.lastInsertId();
    m_audit.record(audit::CatalogueChanged,
                   QStringLiteral("Added %1 to the catalogue of supplier %2.").arg(t.description()).arg(t.supplierId),
                   QStringLiteral("supplier_item"), id);
    transaction.commit();
    return id;
}

void SupplierService::updateItem(const SupplierItem &item)
{
    const SupplierItem old = this->item(item.id);
    SupplierItem t = item;
    t.supplierId = old.supplierId; // an item stays with its supplier
    checkItem(&t, &old);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE supplier_items SET ingredient_id = :ingredient, code = :code, name = :name, "
                                 "pack = :pack, pack_size = :size, last_price = :price, last_currency = :currency, "
                                 "last_price_home = :home, last_price_date = :date, active = :active WHERE id = :id"));
    q.bind(QStringLiteral(":ingredient"), t.ingredientId);
    q.bind(QStringLiteral(":code"), t.code);
    q.bind(QStringLiteral(":name"), t.name);
    q.bind(QStringLiteral(":pack"), t.pack);
    q.bind(QStringLiteral(":size"), t.packSize);
    q.bind(QStringLiteral(":price"), t.hasPrice ? QVariant(t.lastPrice) : nullInteger());
    q.bind(QStringLiteral(":currency"), t.hasPrice ? QVariant(t.lastCurrency) : nullText());
    q.bind(QStringLiteral(":home"), t.hasPrice ? QVariant(t.lastPriceHome) : nullInteger());
    q.bind(QStringLiteral(":date"), t.hasPrice ? QVariant(toDateText(t.lastPriceDate)) : nullText());
    q.bind(QStringLiteral(":active"), t.active ? 1 : 0);
    q.bind(QStringLiteral(":id"), t.id);
    q.exec();
    QString details = QStringLiteral("Changed catalogue item %1.").arg(t.description());
    if (t.hasPrice && (!old.hasPrice || old.lastPrice != t.lastPrice || old.lastCurrency != t.lastCurrency))
        details += QStringLiteral(" Quoted price %1 %2 per pack.")
                       .arg(t.lastCurrency, formatAmount(t.lastPrice, m_currencies.find(t.lastCurrency)));
    m_audit.record(audit::CatalogueChanged, details, QStringLiteral("supplier_item"), t.id);
    transaction.commit();
}

void SupplierService::setItemActive(qint64 id, bool active)
{
    SupplierItem t = item(id);
    if (t.active == active)
        return;
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE supplier_items SET active = :active WHERE id = :id"));
    q.bind(QStringLiteral(":active"), active ? 1 : 0);
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::CatalogueChanged,
                   QStringLiteral("%1 %2.").arg(t.description(),
                                                active ? QStringLiteral("activated") : QStringLiteral("deactivated")),
                   QStringLiteral("supplier_item"), id);
    transaction.commit();
}

bool SupplierService::isItemUsed(qint64 id) const
{
    Query q(m_db, QStringLiteral("SELECT EXISTS (SELECT 1 FROM purchase_order_lines WHERE item_id = :a) "
                                 "OR EXISTS (SELECT 1 FROM receipt_lines WHERE item_id = :b)"));
    q.bind(QStringLiteral(":a"), id);
    q.bind(QStringLiteral(":b"), id);
    q.exec();
    return q.next() && q.int64(0) != 0;
}

void SupplierService::removeItem(qint64 id)
{
    const SupplierItem t = item(id);
    if (isItemUsed(id))
        throw Error(tr("This item has been ordered or delivered, so it can only be deactivated."));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("DELETE FROM supplier_items WHERE id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::CatalogueChanged, QStringLiteral("Deleted catalogue item %1.").arg(t.description()),
                   QStringLiteral("supplier_item"), id);
    transaction.commit();
}

QList<SupplierItem> SupplierService::compare(qint64 ingredientId) const
{
    QList<SupplierItem> result;
    for (const SupplierItem &t : itemsForIngredient(ingredientId)) {
        if (t.hasPrice)
            result << t;
    }
    std::stable_sort(result.begin(), result.end(), [](const SupplierItem &a, const SupplierItem &b) {
        return a.homePricePerUnit() < b.homePricePerUnit();
    });
    return result;
}

} // namespace rm
