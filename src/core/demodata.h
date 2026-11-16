#ifndef RM_DEMODATA_H
#define RM_DEMODATA_H

#include <QCoreApplication>

namespace rm {

class Services;

// Example data for trying the app (section 14, step 7): suppliers in two currencies, ingredients, a menu with
// recipes and a prep recipe, and two months of deliveries, sales, waste, a posted count, payments and expenses,
// up to yesterday. The same every time, apart from the dates, which end today.
class DemoData
{
    Q_DECLARE_TR_FUNCTIONS(DemoData)

public:
    // Only into a database with an account and nothing else yet.
    static bool canLoad(Services &services);
    // In one transaction. Throws Error.
    static void load(Services &services);
};

} // namespace rm

#endif
