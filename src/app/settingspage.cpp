#include "settingspage.h"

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
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->addWidget(ui::headingLabel(tr("Settings")));

    // Restaurant
    QGroupBox *restaurantBox = new QGroupBox(tr("Restaurant"));
    QFormLayout *restaurantForm = new QFormLayout(restaurantBox);
    m_name = new QLineEdit;
    m_name->setObjectName(QStringLiteral("restaurantName"));
    m_name->setMaxLength(100);
    restaurantForm->addRow(tr("&Name:"), m_name);
    m_address = new QPlainTextEdit;
    m_address->setObjectName(QStringLiteral("restaurantAddress"));
    m_address->setTabChangesFocus(true);
    m_address->setFixedHeight(m_address->fontMetrics().lineSpacing() * 4 + 12);
    restaurantForm->addRow(tr("&Address:"), m_address);
    restaurantForm->addRow(ui::plainLabel(tr("The name and address appear on purchase orders.")));
    m_restaurantMessage = ui::messageLabel();
    restaurantForm->addRow(m_restaurantMessage);
    QPushButton *saveRestaurant = new QPushButton(tr("&Save restaurant details"));
    saveRestaurant->setObjectName(QStringLiteral("saveRestaurant"));
    restaurantForm->addRow(saveRestaurant);
    layout->addWidget(restaurantBox);

    // Security
    QGroupBox *securityBox = new QGroupBox(tr("Security"));
    QFormLayout *securityForm = new QFormLayout(securityBox);
    m_idleMinutes = new QSpinBox;
    m_idleMinutes->setObjectName(QStringLiteral("idleMinutes"));
    m_idleMinutes->setRange(Settings::kMinIdleLockMinutes, Settings::kMaxIdleLockMinutes);
    m_idleMinutes->setSuffix(tr(" minutes"));
    QPushButton *saveIdle = new QPushButton(tr("Sa&ve"));
    saveIdle->setObjectName(QStringLiteral("saveIdleLock"));
    QHBoxLayout *idleRow = new QHBoxLayout;
    idleRow->addWidget(m_idleMinutes);
    idleRow->addWidget(saveIdle);
    idleRow->addStretch(1);
    securityForm->addRow(tr("Lock a&fter no use for:"), idleRow);
    m_username = ui::plainLabel();
    securityForm->addRow(tr("Username:"), m_username);
    QPushButton *usernameButton = new QPushButton(tr("Change &username..."));
    usernameButton->setObjectName(QStringLiteral("changeUsername"));
    QPushButton *passwordButton = new QPushButton(tr("Change &password..."));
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
    QGroupBox *purchasingBox = new QGroupBox(tr("Purchasing"));
    QFormLayout *purchasingForm = new QFormLayout(purchasingBox);
    m_priceAlert = new QLineEdit;
    m_priceAlert->setObjectName(QStringLiteral("priceAlert"));
    m_priceAlert->setMaximumWidth(100);
    QPushButton *savePriceAlert = new QPushButton(tr("Sav&e"));
    savePriceAlert->setObjectName(QStringLiteral("savePriceAlert"));
    QHBoxLayout *alertRow = new QHBoxLayout;
    alertRow->addWidget(m_priceAlert);
    alertRow->addWidget(ui::plainLabel(QStringLiteral("%")));
    alertRow->addWidget(savePriceAlert);
    alertRow->addStretch(1);
    purchasingForm->addRow(tr("Flag a price change of &more than:"), alertRow);
    m_purchasingMessage = ui::messageLabel();
    purchasingForm->addRow(m_purchasingMessage);
    layout->addWidget(purchasingBox);
    connect(savePriceAlert, &QPushButton::clicked, this, &SettingsPage::savePriceAlert);
    connect(m_priceAlert, &QLineEdit::returnPressed, this, &SettingsPage::savePriceAlert);

    // Menu
    QGroupBox *menuBox = new QGroupBox(tr("Menu"));
    QFormLayout *menuForm = new QFormLayout(menuBox);
    m_targetFoodCost = new QLineEdit;
    m_targetFoodCost->setObjectName(QStringLiteral("targetFoodCost"));
    m_targetFoodCost->setMaximumWidth(100);
    QPushButton *saveTarget = new QPushButton(tr("Save &target"));
    saveTarget->setObjectName(QStringLiteral("saveTargetFoodCost"));
    QHBoxLayout *targetRow = new QHBoxLayout;
    targetRow->addWidget(m_targetFoodCost);
    targetRow->addWidget(ui::plainLabel(QStringLiteral("%")));
    targetRow->addWidget(saveTarget);
    targetRow->addStretch(1);
    menuForm->addRow(tr("Target &food cost:"), targetRow);
    menuForm->addRow(ui::plainLabel(tr("Dishes whose food cost is above this share of the price are highlighted.")));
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
    ui::setMessage(m_restaurantMessage, tr("Saved."), false);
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
    ui::setMessage(m_securityMessage, tr("Saved."), false);
    emit idleMinutesChanged(m_idleMinutes->value());
}

void SettingsPage::savePriceAlert()
{
    qint64 basisPoints = 0;
    if (!parseScaled(m_priceAlert->text(), 2, &basisPoints)) {
        ui::setMessage(m_purchasingMessage, tr("Enter a percentage, such as 5 or 2.5."));
        return;
    }
    try {
        m_services.settings().setPriceAlertBasisPoints(int(qBound<qint64>(-1, basisPoints, 1000000)));
    } catch (const Error &e) {
        ui::setMessage(m_purchasingMessage, e.message());
        return;
    }
    ui::setMessage(m_purchasingMessage, tr("Saved."), false);
}

void SettingsPage::saveTargetFoodCost()
{
    qint64 basisPoints = 0;
    if (!parseScaled(m_targetFoodCost->text(), 2, &basisPoints)) {
        ui::setMessage(m_menuMessage, tr("Enter a percentage, such as 30 or 28.5."));
        return;
    }
    try {
        m_services.settings().setTargetFoodCostBasisPoints(int(qBound<qint64>(-1, basisPoints, 1000000)));
    } catch (const Error &e) {
        ui::setMessage(m_menuMessage, e.message());
        return;
    }
    ui::setMessage(m_menuMessage, tr("Saved."), false);
}

void SettingsPage::changePassword()
{
    ChangePasswordDialog dialog(m_services.account(), this);
    if (dialog.exec() == QDialog::Accepted)
        ui::setMessage(m_securityMessage, tr("Your password has been changed."), false);
}

void SettingsPage::changeUsername()
{
    ChangeUsernameDialog dialog(m_services.account(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    load();
    ui::setMessage(m_securityMessage, tr("Your username has been changed."), false);
    emit accountChanged();
}

} // namespace rm
