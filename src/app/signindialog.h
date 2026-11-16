#ifndef RM_SIGNINDIALOG_H
#define RM_SIGNINDIALOG_H

#include <QByteArray>
#include <QDialog>
#include <QTimer>

class QLabel;
class QLineEdit;
class QPushButton;

namespace rm {

class Services;

// Sign in (FR-A2), with the way to a forgotten-password reset (FR-A5).
class SignInDialog : public QDialog
{
    Q_OBJECT

public:
    SignInDialog(Services &services, const QString &machineCode, const QByteArray &publicKey,
                 QWidget *parent = nullptr);

private slots:
    void signIn();
    void forgotPassword();
    void updateWait();

private:
    Services &m_services;
    QString m_machineCode;
    QByteArray m_publicKey;
    QLineEdit *m_username;
    QLineEdit *m_password;
    QPushButton *m_signIn;
    QLabel *m_message;
    QTimer m_timer;
    bool m_showingWait;
};

} // namespace rm

#endif
