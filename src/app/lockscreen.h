#ifndef RM_LOCKSCREEN_H
#define RM_LOCKSCREEN_H

#include <QDialog>
#include <QElapsedTimer>
#include <QList>
#include <QPointer>
#include <QTimer>

class QLabel;
class QLineEdit;
class QPushButton;

namespace rm {

class AccountService;
class Services;

// The password prompt shown while the app is locked (FR-A3). It can't be closed or cancelled.
class LockDialog : public QDialog
{
    Q_OBJECT

public:
    LockDialog(AccountService &account, QWidget *parent);

signals:
    void unlocked();

protected:
    void reject() override;
    void closeEvent(QCloseEvent *event) override;

private slots:
    void tryUnlock();
    void quitApp();
    void updateWait();

private:
    AccountService &m_account;
    QLineEdit *m_password;
    QPushButton *m_unlock;
    QLabel *m_message;
    QTimer m_timer;
};

// The idle lock (FR-A3). After the set time without keyboard or mouse input, or on Ctrl+L, every window of
// the app is covered and a password prompt is shown on top. Nothing underneath is closed, so work in an open
// form is still there after unlocking.
class IdleLock : public QObject
{
    Q_OBJECT

public:
    IdleLock(Services &services, QWidget *mainWindow, QObject *parent = nullptr);
    ~IdleLock() override;

    bool isLocked() const { return m_locked; }
    LockDialog *lockDialog() const { return m_dialog; }
    int coverCount() const;

    // For tests: a timeout shorter than a minute.
    void setTimeoutMilliseconds(qint64 ms) { m_timeoutMs = ms; }

public slots:
    void lock();
    void setTimeoutMinutes(int minutes);

signals:
    void lockedChanged(bool locked);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void checkIdle();
    void onUnlocked();

private:
    void coverWindows();
    void removeCovers();

    Services &m_services;
    QPointer<QWidget> m_mainWindow;
    QTimer m_timer;
    QElapsedTimer m_sinceInput;
    qint64 m_timeoutMs;
    bool m_locked;
    QList<QPointer<QWidget> > m_covers;
    QPointer<LockDialog> m_dialog;
    QPointer<QWidget> m_focus;
};

} // namespace rm

#endif
