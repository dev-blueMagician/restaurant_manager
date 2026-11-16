#ifndef RM_ACCOUNTDIALOGS_H
#define RM_ACCOUNTDIALOGS_H

#include <QDialog>

class QLabel;
class QLineEdit;

namespace rm {

class AccountService;

// Change password (FR-A4): the current password is required.
class ChangePasswordDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ChangePasswordDialog(AccountService &account, QWidget *parent = nullptr);

private slots:
    void save();

private:
    AccountService &m_account;
    QLineEdit *m_current;
    QLineEdit *m_password;
    QLineEdit *m_again;
    QLabel *m_message;
};

// Change username (FR-A4): the password is required.
class ChangeUsernameDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ChangeUsernameDialog(AccountService &account, QWidget *parent = nullptr);

private slots:
    void save();

private:
    AccountService &m_account;
    QLineEdit *m_username;
    QLineEdit *m_password;
    QLabel *m_message;
};

} // namespace rm

#endif
