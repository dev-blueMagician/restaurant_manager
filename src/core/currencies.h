#ifndef RM_CURRENCIES_H
#define RM_CURRENCIES_H

#include "money.h"

#include <QCoreApplication>
#include <QList>

namespace rm {

class Database;

// Currencies offered at first run (FR-C1). Decimals are those in everyday use, so TWD has none.
QList<Currency> commonCurrencies();

// Reads currencies from the database. Adding currencies and rates comes in build step 2.
class CurrencyService
{
    Q_DECLARE_TR_FUNCTIONS(CurrencyService)

public:
    explicit CurrencyService(Database &db);

    bool hasHome() const;
    // Throws Error if there is no home currency yet.
    Currency home() const;
    // Returns an invalid Currency if there is none with this code.
    Currency find(const QString &code) const;

private:
    Database &m_db;
};

} // namespace rm

#endif
