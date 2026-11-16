#ifndef RM_PLACEHOLDERPAGE_H
#define RM_PLACEHOLDERPAGE_H

#include <QWidget>

namespace rm {

// Stands in for a part of the app that a later build step adds (section 14).
class PlaceholderPage : public QWidget
{
    Q_OBJECT

public:
    PlaceholderPage(const QString &title, int buildStep, QWidget *parent = nullptr);
};

} // namespace rm

#endif
