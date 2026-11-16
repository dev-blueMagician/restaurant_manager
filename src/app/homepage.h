#ifndef RM_HOMEPAGE_H
#define RM_HOMEPAGE_H

#include <QWidget>

namespace rm {

class Services;

// The home screen. The dashboard (section 9) is built in step 6; for now it greets the manager.
class HomePage : public QWidget
{
    Q_OBJECT

public:
    explicit HomePage(Services &services, QWidget *parent = nullptr);
};

} // namespace rm

#endif
