#ifndef RM_KEYGENWINDOW_H
#define RM_KEYGENWINDOW_H

#include <QWidget>

#include <memory>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;

namespace rm {

namespace licence {
class VendorKey;
}

// The key generator's window (FR-L5). It works with one private key file; the log of issued keys is kept beside
// it as issued_keys.csv.
class KeygenWindow : public QWidget
{
    Q_OBJECT

public:
    explicit KeygenWindow(const QString &keyFilePath, QWidget *parent = nullptr);
    ~KeygenWindow() override;

    QString keyFilePath() const { return m_keyFilePath; }
    QString logPath() const;
    bool isUnlocked() const;

    // Unlocks the key file with a passphrase. Returns false and sets *error if it can't.
    bool unlockWith(const QString &passphrase, QString *error);

signals:
    void keyFilePathChanged(const QString &path);

private slots:
    void createKeyFile();
    void openKeyFile();
    void issue();
    void copyResult();
    void saveResult();
    void updateState();

private:
    bool unlock();
    void setKeyFilePath(const QString &path);
    void showError(const QString &message);

    QString m_keyFilePath;
    std::unique_ptr<licence::VendorKey> m_key;
    QLabel *m_fileLabel;
    QLabel *m_stateLabel;
    QRadioButton *m_licenceKind;
    QRadioButton *m_resetKind;
    QLineEdit *m_code;
    QLineEdit *m_note;
    QCheckBox *m_identityChecked;
    QPlainTextEdit *m_result;
    QPushButton *m_issue;
    QPushButton *m_copy;
    QPushButton *m_save;
    QLabel *m_message;
};

} // namespace rm

#endif
