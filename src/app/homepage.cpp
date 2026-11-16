#include "homepage.h"

#include "currencies.h"
#include "error.h"
#include "services.h"
#include "uihelpers.h"

#include <QLabel>
#include <QVBoxLayout>

namespace rm {

HomePage::HomePage(Services &services, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("homePage"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->addWidget(ui::headingLabel(tr("Home")));

    QString currency;
    try {
        const Currency home = services.currencies().home();
        currency = QStringLiteral("%1 (%2)").arg(home.code, home.symbol);
    } catch (const Error &) {
    }
    QLabel *text = ui::plainLabel(tr("Home currency: %1\n\n"
                                     "The dashboard with today's figures, low stock and payments due is added in a "
                                     "later build step.")
                                      .arg(currency));
    text->setWordWrap(true);
    layout->addWidget(text);
    layout->addStretch(1);
}

} // namespace rm
