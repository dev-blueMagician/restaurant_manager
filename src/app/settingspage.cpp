#include "settingspage.h"
#include "texts.h"

#include "accountdialogs.h"
#include "decimal.h"
#include "error.h"
#include "services.h"
#include "settings.h"
#include "uihelpers.h"

#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace rm {

SettingsPage::SettingsPage(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("settingsPage"));
    QVBoxLayout *layout = new QVBoxLayout(ui::scrollingContent(this));
    layout->setContentsMargins(24, 24, 24, 24);
    layout->addWidget(ui::headingLabel(T("settingspage.settings")));

    // Restaurant
    QGroupBox *restaurantBox = new QGroupBox(T("settingspage.restaurant"));
    QFormLayout *restaurantForm = new QFormLayout(restaurantBox);
    m_name = new QLineEdit;
    m_name->setObjectName(QStringLiteral("restaurantName"));
    m_name->setMaxLength(100);
    restaurantForm->addRow(T("settingspage.name"), m_name);
    m_address = new QPlainTextEdit;
    m_address->setObjectName(QStringLiteral("restaurantAddress"));
    m_address->setTabChangesFocus(true);
    m_address->setFixedHeight(m_address->fontMetrics().lineSpacing() * 4 + 12);
    restaurantForm->addRow(T("settingspage.address"), m_address);
    restaurantForm->addRow(ui::plainLabel(T("settingspage.name_and_address_appear_on")));
    m_restaurantMessage = ui::messageLabel();
    restaurantForm->addRow(m_restaurantMessage);
    QPushButton *saveRestaurant = new QPushButton(T("settingspage.save_restaurant_details"));
    saveRestaurant->setObjectName(QStringLiteral("saveRestaurant"));
    restaurantForm->addRow(saveRestaurant);
    layout->addWidget(restaurantBox);

    // Security
    QGroupBox *securityBox = new QGroupBox(T("settingspage.security"));
    QFormLayout *securityForm = new QFormLayout(securityBox);
    m_idleMinutes = new QSpinBox;
    m_idleMinutes->setObjectName(QStringLiteral("idleMinutes"));
    m_idleMinutes->setRange(Settings::kMinIdleLockMinutes, Settings::kMaxIdleLockMinutes);
    m_idleMinutes->setSuffix(T("settingspage.minutes"));
    QPushButton *saveIdle = new QPushButton(T("settingspage.save"));
    saveIdle->setObjectName(QStringLiteral("saveIdleLock"));
    QHBoxLayout *idleRow = new QHBoxLayout;
    idleRow->addWidget(m_idleMinutes);
    idleRow->addWidget(saveIdle);
    idleRow->addStretch(1);
    securityForm->addRow(T("settingspage.lock_after_no_use_for"), idleRow);
    m_username = ui::plainLabel();
    securityForm->addRow(T("settingspage.username"), m_username);
    QPushButton *usernameButton = new QPushButton(T("settingspage.change_username"));
    usernameButton->setObjectName(QStringLiteral("changeUsername"));
    QPushButton *passwordButton = new QPushButton(T("settingspage.change_password"));
    passwordButton->setObjectName(QStringLiteral("changePassword"));
    QHBoxLayout *accountRow = new QHBoxLayout;
    accountRow->addWidget(usernameButton);
    accountRow->addWidget(passwordButton);
    accountRow->addStretch(1);
    securityForm->addRow(accountRow);
    m_securityMessage = ui::messageLabel();
    securityForm->addRow(m_securityMessage);
    layout->addWidget(securityBox);

    // Purchasing
    QGroupBox *purchasingBox = new QGroupBox(T("settingspage.purchasing"));
    QFormLayout *purchasingForm = new QFormLayout(purchasingBox);
    m_priceAlert = new QLineEdit;
    m_priceAlert->setObjectName(QStringLiteral("priceAlert"));
    m_priceAlert->setMaximumWidth(100);
    QPushButton *savePriceAlert = new QPushButton(T("settingspage.save_2"));
    savePriceAlert->setObjectName(QStringLiteral("savePriceAlert"));
    QHBoxLayout *alertRow = new QHBoxLayout;
    alertRow->addWidget(m_priceAlert);
    alertRow->addWidget(ui::plainLabel(QStringLiteral("%")));
    alertRow->addWidget(savePriceAlert);
    alertRow->addStretch(1);
    purchasingForm->addRow(T("settingspage.flag_price_change_of_more"), alertRow);
    m_purchasingMessage = ui::messageLabel();
    purchasingForm->addRow(m_purchasingMessage);
    layout->addWidget(purchasingBox);
    connect(savePriceAlert, &QPushButton::clicked, this, &SettingsPage::savePriceAlert);
    connect(m_priceAlert, &QLineEdit::returnPressed, this, &SettingsPage::savePriceAlert);

    // Menu
    QGroupBox *menuBox = new QGroupBox(T("settingspage.menu"));
    QFormLayout *menuForm = new QFormLayout(menuBox);
    m_targetFoodCost = new QLineEdit;
    m_targetFoodCost->setObjectName(QStringLiteral("targetFoodCost"));
    m_targetFoodCost->setMaximumWidth(100);
    QPushButton *saveTarget = new QPushButton(T("settingspage.save_target"));
    saveTarget->setObjectName(QStringLiteral("saveTargetFoodCost"));
    QHBoxLayout *targetRow = new QHBoxLayout;
    targetRow->addWidget(m_targetFoodCost);
    targetRow->addWidget(ui::plainLabel(QStringLiteral("%")));
    targetRow->addWidget(saveTarget);
    targetRow->addStretch(1);
    menuForm->addRow(T("settingspage.target_food_cost"), targetRow);
    menuForm->addRow(ui::plainLabel(T("settingspage.dishes_whose_food_cost_is")));
    m_menuMessage = ui::messageLabel();
    menuForm->addRow(m_menuMessage);
    layout->addWidget(menuBox);
    connect(saveTarget, &QPushButton::clicked, this, &SettingsPage::saveTargetFoodCost);
    connect(m_targetFoodCost, &QLineEdit::returnPressed, this, &SettingsPage::saveTargetFoodCost);

    layout->addStretch(1);

    connect(saveRestaurant, &QPushButton::clicked, this, &SettingsPage::saveRestaurant);
    connect(saveIdle, &QPushButton::clicked, this, &SettingsPage::saveIdleLock);
    connect(usernameButton, &QPushButton::clicked, this, &SettingsPage::changeUsername);
    connect(passwordButton, &QPushButton::clicked, this, &SettingsPage::changePassword);

    load();
}

void SettingsPage::load()
{
    try {
        m_name->setText(m_services.settings().restaurantName());
        m_address->setPlainText(m_services.settings().restaurantAddress());
        m_idleMinutes->setValue(m_services.settings().idleLockMinutes());
        m_priceAlert->setText(formatScaled(m_services.settings().priceAlertBasisPoints(), 2, 0));
        m_targetFoodCost->setText(formatScaled(m_services.settings().targetFoodCostBasisPoints(), 2, 0));
        m_username->setText(m_services.account().username());
    } catch (const Error &e) {
        ui::setMessage(m_restaurantMessage, e.message());
    }
}

void SettingsPage::saveRestaurant()
{
    try {
        m_services.settings().setRestaurantDetails(m_name->text(), m_address->toPlainText());
    } catch (const Error &e) {
        ui::setMessage(m_restaurantMessage, e.message());
        return;
    }
    ui::setMessage(m_restaurantMessage, T("settingspage.saved"), false);
    load();
    emit accountChanged();
}

void SettingsPage::saveIdleLock()
{
    try {
        m_services.settings().setIdleLockMinutes(m_idleMinutes->value());
    } catch (const Error &e) {
        ui::setMessage(m_securityMessage, e.message());
        return;
    }
    ui::setMessage(m_securityMessage, T("settingspage.saved"), false);
    emit idleMinutesChanged(m_idleMinutes->value());
}

void SettingsPage::savePriceAlert()
{
    qint64 basisPoints = 0;
    if (!parseScaled(m_priceAlert->text(), 2, &basisPoints)) {
        ui::setMessage(m_purchasingMessage, T("settingspage.enter_percentage_such_as_5"));
        return;
    }
    try {
        m_services.settings().setPriceAlertBasisPoints(int(qBound<qint64>(-1, basisPoints, 1000000)));
    } catch (const Error &e) {
        ui::setMessage(m_purchasingMessage, e.message());
        return;
    }
    ui::setMessage(m_purchasingMessage, T("settingspage.saved"), false);
}

void SettingsPage::saveTargetFoodCost()
{
    qint64 basisPoints = 0;
    if (!parseScaled(m_targetFoodCost->text(), 2, &basisPoints)) {
        ui::setMessage(m_menuMessage, T("settingspage.enter_percentage_such_as_30"));
        return;
    }
    try {
        m_services.settings().setTargetFoodCostBasisPoints(int(qBound<qint64>(-1, basisPoints, 1000000)));
    } catch (const Error &e) {
        ui::setMessage(m_menuMessage, e.message());
        return;
    }
    ui::setMessage(m_menuMessage, T("settingspage.saved"), false);
}

void SettingsPage::changePassword()
{
    ChangePasswordDialog dialog(m_services.account(), this);
    if (dialog.exec() == QDialog::Accepted)
        ui::setMessage(m_securityMessage, T("settingspage.your_password_has_been_changed"), false);
}

void SettingsPage::changeUsername()
{
    ChangeUsernameDialog dialog(m_services.account(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    load();
    ui::setMessage(m_securityMessage, T("settingspage.your_username_has_been_changed"), false);
    emit accountChanged();
}

} // namespace rm
