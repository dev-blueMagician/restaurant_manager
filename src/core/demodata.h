#ifndef RM_DEMODATA_H
#define RM_DEMODATA_H

#include <QCoreApplication>

namespace rm {

class Services;

// Example data for trying the app (section 14, steps 7 and 14): suppliers in two currencies, ingredients, a menu
// with recipes and a prep recipe priced in a second currency too, rooms and tables, customers, a clerk, and two
// months of deliveries, bills, customer payments, waste, a posted count, supplier payments and expenses, up to
// yesterday. The same every time, apart from the dates, which end today.
class DemoData
{
    Q_DECLARE_TR_FUNCTIONS(DemoData)

public:
    // Only into a database with an account and nothing else yet.
    static bool canLoad(Services &services);
    // In one transaction. Throws Error.
    static void load(Services &services);

    // The clerk the demo data adds, and the password (a mock one, for trying the app).
    static const char kClerkName[];
    static const char kClerkPassword[];
};

} // namespace rm

#endif
