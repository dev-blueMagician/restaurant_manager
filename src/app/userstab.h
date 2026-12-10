#ifndef RM_USERSTAB_H
#define RM_USERSTAB_H

#include <QDialog>
#include <QMap>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStandardItemModel;
class QTableView;

namespace rm {

class Services;

// Adds a user (FR-U2), or sets a new password for one when userId is given.
class UserDialog : public QDialog
{
    Q_OBJECT

public:
    // userId 0 adds a user; otherwise the dialog sets that user's password.
    UserDialog(Services &services, qint64 userId, QWidget *parent = nullptr);
    qint64 userId() const { return m_userId; }

public slots:
    void save();

private:
    Services &m_services;
    qint64 m_userId;
    bool m_adding;
    QLineEdit *m_username;
    QComboBox *m_role;
    QLineEdit *m_password;
    QLineEdit *m_again;
    QLabel *m_message;
};

// Settings > Users (FR-U2): admins add users, change their role, set their password and deactivate them.
class UsersTab : public QWidget
{
    Q_OBJECT

public:
    explicit UsersTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void newUser();
    void changeRole();
    void setPassword();
    void toggleActive();
    void selectionChanged();
    void saveClerkAccess();

private:
    Services &m_services;
    QMap<QString, QCheckBox *> m_access; // what clerks may use, by AccountService's codes
    QTableView *m_table;
    QStandardItemModel *m_model;
    QPushButton *m_role;
    QPushButton *m_toggle;
    QLabel *m_message;
};

} // namespace rm

#endif
