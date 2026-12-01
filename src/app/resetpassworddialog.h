#ifndef RM_RESETPASSWORDDIALOG_H
#define RM_RESETPASSWORDDIALOG_H

#include <QByteArray>
#include <QDialog>

class QLabel;
class QLineEdit;
class QPlainTextEdit;

namespace rm {

class Services;

// Forgotten password (FR-A5): shows the reset request code, takes the vendor's reset code and a new password.
class ResetPasswordDialog : public QDialog
{
    Q_OBJECT

public:
    // For the admin with this username (FR-U6: clerks ask an admin instead).
    ResetPasswordDialog(Services &services, const QString &username, const QString &machineCode,
                        const QByteArray &publicKey, QWidget *parent = nullptr);

    // The admin's username, once the password has been reset.
    QString username() const { return m_username; }

private slots:
    void copyRequest();
    void newRequest();
    void reset();

private:
    void showRequest(const QString &request);

    Services &m_services;
    QString m_machineCode;
    QByteArray m_publicKey;
    QString m_requestText;
    QString m_username;
    QLineEdit *m_request;
    QPlainTextEdit *m_code;
    QLineEdit *m_password;
    QLineEdit *m_again;
    QLabel *m_message;
};

} // namespace rm

#endif
