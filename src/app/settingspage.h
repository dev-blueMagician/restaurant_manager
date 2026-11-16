#ifndef RM_SETTINGSPAGE_H
#define RM_SETTINGSPAGE_H

#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;

namespace rm {

class Services;

// Settings (section 10). Step 1 has the restaurant details, the idle lock and the account. Currencies, rates
// and the editable lists are added with the steps that use them.
class SettingsPage : public QWidget
{
    Q_OBJECT

public:
    explicit SettingsPage(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh() { load(); }

signals:
    void idleMinutesChanged(int minutes);
    // The restaurant name or the username changed.
    void accountChanged();

private slots:
    void saveRestaurant();
    void saveIdleLock();
    void savePriceAlert();
    void saveTargetFoodCost();
    void changePassword();
    void changeUsername();

private:
    void load();

    Services &m_services;
    QLineEdit *m_name;
    QPlainTextEdit *m_address;
    QLabel *m_restaurantMessage;
    QSpinBox *m_idleMinutes;
    QLabel *m_securityMessage;
    QLabel *m_username;
    QLineEdit *m_priceAlert;
    QLabel *m_purchasingMessage;
    QLineEdit *m_targetFoodCost;
    QLabel *m_menuMessage;
};

} // namespace rm

#endif
