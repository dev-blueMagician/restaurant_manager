#include "placeholderpage.h"

#include "uihelpers.h"

#include <QLabel>
#include <QVBoxLayout>

namespace rm {

PlaceholderPage::PlaceholderPage(const QString &title, int buildStep, QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->addWidget(ui::headingLabel(title));
    QLabel *text = ui::plainLabel(tr("This part of the app is added in build step %1.").arg(buildStep));
    text->setWordWrap(true);
    layout->addWidget(text);
    layout->addStretch(1);
}

} // namespace rm
