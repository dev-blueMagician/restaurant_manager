#include "userstab.h"

#include "account.h"
#include "error.h"
#include "services.h"
#include "texts.h"
#include "uihelpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardItemModel>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {

// --- UserDialog ---

UserDialog::UserDialog(Services &services, qint64 userId, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_userId(userId)
    , m_adding(userId == 0)
    , m_username(nullptr)
    , m_role(nullptr)
{
    ui::prepareDialog(this);
    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    if (m_adding) {
        setWindowTitle(T("userstab.new_user"));
        m_username = new QLineEdit;
        m_username->setObjectName(QStringLiteral("username"));
        m_username->setMaxLength(64);
        form->addRow(T("userstab.username"), m_username);
        m_role = new QComboBox;
        m_role->setObjectName(QStringLiteral("role"));
        m_role->addItem(roleName(Role::Clerk), int(Role::Clerk));
        m_role->addItem(roleName(Role::Admin), int(Role::Admin));
        form->addRow(T("userstab.role"), m_role);
    } else {
        const User user = services.account().user(userId);
        setWindowTitle(T("userstab.new_password_for").arg(user.username));
        layout->addWidget(ui::titleLabel(T("userstab.new_password_for").arg(user.username)));
    }
    m_password = ui::passwordEdit();
    m_password->setObjectName(QStringLiteral("password"));
    form->addRow(T("userstab.password"), m_password);
    m_again = ui::passwordEdit();
    m_again->setObjectName(QStringLiteral("passwordAgain"));
    form->addRow(T("userstab.password_again"), m_again);
    layout->addLayout(form);
    layout->addWidget(ui::hintLabel(m_adding ? T("userstab.add_hint") : T("userstab.password_hint")));
    m_message = ui::messageLabel();
    layout->addWidget(m_message);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("save"));
    connect(buttons, &QDialogButtonBox::accepted, this, &UserDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    resize(420, sizeHint().height());
}

void UserDialog::save()
{
    try {
        ui::BusyCursor busy;
        if (m_adding)
            m_userId = m_services.account().addUser(m_username->text(), Role(m_role->currentData().toInt()),
                                                    m_password->text(), m_again->text());
        else
            m_services.account().setUserPassword(m_userId, m_password->text(), m_again->text());
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

// --- UsersTab ---

UsersTab::UsersTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("usersTab"));
    QVBoxLayout *layout = new QVBoxLayout(ui::scrollingContent(this));
    layout->addWidget(ui::hintLabel(T("userstab.intro")));
    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("usersTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("userstab.username_column") << T("userstab.role_column")
                                                     << T("userstab.status_column"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    QHBoxLayout *buttons = new QHBoxLayout;
    QPushButton *add = new QPushButton(T("userstab.add_user"));
    add->setObjectName(QStringLiteral("newUser"));
    m_role = new QPushButton(T("userstab.make_admin"));
    m_role->setObjectName(QStringLiteral("changeRole"));
    QPushButton *password = new QPushButton(T("userstab.set_password"));
    password->setObjectName(QStringLiteral("setPassword"));
    m_toggle = new QPushButton(T("userstab.deactivate"));
    m_toggle->setObjectName(QStringLiteral("toggleUser"));
    buttons->addWidget(add);
    buttons->addWidget(m_role);
    buttons->addWidget(password);
    buttons->addWidget(m_toggle);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    // FR-U4: what clerks may use, chosen here for this restaurant.
    QGroupBox *access = new QGroupBox(T("userstab.clerk_access"));
    access->setObjectName(QStringLiteral("clerkAccess"));
    QVBoxLayout *accessLayout = new QVBoxLayout(access);
    accessLayout->addWidget(ui::hintLabel(T("userstab.clerk_access_hint")));
    QGridLayout *grid = new QGridLayout;
    grid->addWidget(ui::titleLabel(T("userstab.clerk_pages")), 0, 0);
    grid->addWidget(ui::titleLabel(T("userstab.clerk_abilities")), 0, 1);
    const QStringList pageNames = QStringList()
        << T("mainwindow.home") << T("mainwindow.daily_sales") << T("mainwindow.customers")
        << T("mainwindow.ingredients_stock") << T("mainwindow.recipes_menu") << T("mainwindow.suppliers")
        << T("mainwindow.purchasing") << T("mainwindow.finance") << T("mainwindow.reports");
    const QStringList abilityNames = QStringList()
        << T("userstab.may_day_summary") << T("userstab.may_change_prices") << T("userstab.may_earlier_days")
        << T("userstab.may_void_payments");
    const QStringList pages = AccountService::clerkPages();
    const QStringList abilities = AccountService::clerkAbilities();
    for (int i = 0; i < pages.size(); ++i) {
        QCheckBox *box = new QCheckBox(pageNames.value(i));
        box->setObjectName(QStringLiteral("access_") + pages.at(i));
        m_access.insert(pages.at(i), box);
        grid->addWidget(box, i + 1, 0);
    }
    for (int i = 0; i < abilities.size(); ++i) {
        QCheckBox *box = new QCheckBox(abilityNames.value(i));
        box->setObjectName(QStringLiteral("access_") + abilities.at(i));
        m_access.insert(abilities.at(i), box);
        grid->addWidget(box, i + 1, 1);
    }
    grid->setColumnStretch(1, 1);
    accessLayout->addLayout(grid);
    QHBoxLayout *accessButtons = new QHBoxLayout;
    QPushButton *saveAccess = new QPushButton(T("userstab.save_clerk_access"));
    saveAccess->setObjectName(QStringLiteral("saveClerkAccess"));
    accessButtons->addWidget(saveAccess);
    accessButtons->addStretch(1);
    accessLayout->addLayout(accessButtons);
    layout->addWidget(access);
    connect(saveAccess, &QPushButton::clicked, this, &UsersTab::saveClerkAccess);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &UsersTab::selectionChanged);
    connect(add, &QPushButton::clicked, this, &UsersTab::newUser);
    connect(m_role, &QPushButton::clicked, this, &UsersTab::changeRole);
    connect(password, &QPushButton::clicked, this, &UsersTab::setPassword);
    connect(m_toggle, &QPushButton::clicked, this, &UsersTab::toggleActive);
    refresh();
}

void UsersTab::saveClerkAccess()
{
    QStringList access;
    for (auto it = m_access.constBegin(); it != m_access.constEnd(); ++it) {
        if (it.value()->isChecked())
            access << it.key();
    }
    try {
        m_services.account().setClerkAccess(access);
        ui::setMessage(m_message, T("userstab.clerk_access_saved"), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

void UsersTab::refresh()
{
    try {
        const QStringList access = m_services.account().clerkAccess();
        for (auto it = m_access.constBegin(); it != m_access.constEnd(); ++it)
            it.value()->setChecked(access.contains(it.key()));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    const qint64 keep = ui::selectedId(m_table);
    m_model->removeRows(0, m_model->rowCount());
    try {
        for (const User &u : m_services.account().users()) {
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(u.username, false, u.id) << ui::cell(roleName(u.role))
                               << ui::cell(u.active ? QString() : T("userstab.inactive")));
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
    if (!ui::selectId(m_table, keep) && m_model->rowCount() > 0)
        m_table->selectRow(0);
    selectionChanged();
}

void UsersTab::selectionChanged()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        const User u = m_services.account().user(id);
        m_role->setText(u.isAdmin() ? T("userstab.make_clerk") : T("userstab.make_admin"));
        m_toggle->setText(u.active ? T("userstab.deactivate") : T("userstab.activate"));
    } catch (const Error &) {
    }
}

void UsersTab::newUser()
{
    UserDialog dialog(m_services, 0, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    refresh();
    ui::selectId(m_table, dialog.userId());
}

void UsersTab::changeRole()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        const User u = m_services.account().user(id);
        const Role role = u.isAdmin() ? Role::Clerk : Role::Admin;
        m_services.account().setRole(id, role);
        ui::setMessage(m_message, T("userstab.role_changed").arg(u.username, roleName(role)), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

void UsersTab::setPassword()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    UserDialog dialog(m_services, id, this);
    if (dialog.exec() == QDialog::Accepted)
        ui::setMessage(m_message, T("userstab.password_set"), false);
}

void UsersTab::toggleActive()
{
    const qint64 id = ui::selectedId(m_table);
    if (id == 0)
        return;
    try {
        const User u = m_services.account().user(id);
        m_services.account().setUserActive(id, !u.active);
        ui::setMessage(m_message, u.active ? T("userstab.deactivated").arg(u.username)
                                           : T("userstab.activated").arg(u.username),
                       false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

} // namespace rm
