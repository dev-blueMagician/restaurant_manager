#ifndef RM_ACTIVATIONDIALOG_H
#define RM_ACTIVATIONDIALOG_H

#include <QByteArray>
#include <QDialog>

class QLabel;
class QLineEdit;
class QPlainTextEdit;

namespace rm {

class Services;

// The activation screen (FR-L2): shows the machine code and accepts a licence key. Nothing else in the app can
// be reached from it. On success the key is saved to licence.key and the dialog is accepted.
class ActivationDialog : public QDialog
{
    Q_OBJECT

public:
    // problem, if not empty, explains why the saved key was refused (FR-L4).
    ActivationDialog(Services &services, const QString &machineCode, const QByteArray &publicKey,
                     const QString &problem, QWidget *parent = nullptr);

private slots:
    void copyMachineCode();
    void loadFromFile();
    void activate();

private:
    Services &m_services;
    QString m_machineCode;
    QByteArray m_publicKey;
    QLineEdit *m_codeEdit;
    QPlainTextEdit *m_keyEdit;
    QLabel *m_message;
};

} // namespace rm

#endif
