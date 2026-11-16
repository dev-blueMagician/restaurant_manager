#ifndef RM_ACCOUNT_H
#define RM_ACCOUNT_H

#include "money.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QString>

namespace rm {

class AuditLog;
class Clock;
class Database;
class Settings;

// The manager account and its security (section 3).
class AccountService
{
    Q_DECLARE_TR_FUNCTIONS(AccountService)

public:
    AccountService(Database &db, AuditLog &audit, Settings &settings, const Clock &clock);

    // --- First run (FR-A1) ---

    struct NewAccount
    {
        QString restaurantName;
        Currency homeCurrency;
        QString username;
        QString password;
        QString passwordAgain;
    };

    bool hasAccount() const;

    // Creates the account, the home currency and the restaurant name in one step. Throws Error with a message
    // for the manager if anything is wrong.
    void createAccount(const NewAccount &account);

    QString username() const;

    // --- Signing in (FR-A2) and unlocking (FR-A3) ---

    enum class Result { Ok, Wrong, MustWait };

    // Checks the username (ignoring case) and password. After 5 failures in a row, every further try must wait
    // (see waitSecondsAfter()); tries made while waiting are refused without being checked. *waitSeconds is
    // set to the wait now in force, or 0.
    Result signIn(const QString &username, const QString &password, int *waitSeconds);

    // The same, for the lock screen, which only asks for the password. Shares the failure count with signIn().
    Result unlock(const QString &password, int *waitSeconds);

    // The same again, for actions that ask for the password once more, such as a restore (section 10). Success
    // isn't written to the audit log; the action is.
    Result confirmPassword(const QString &password, int *waitSeconds);

    // Seconds before another try is allowed, or 0.
    int secondsToWait() const;

    // 0 for fewer than 5 failures, then 30 seconds, doubling with each failure, up to 15 minutes.
    static int waitSecondsAfter(int failures);

    // --- Changing the account (FR-A4) ---

    void changePassword(const QString &currentPassword, const QString &newPassword, const QString &again);
    void changeUsername(const QString &password, const QString &newUsername);

    // --- Forgotten password (FR-A5) ---

    // The pending reset request code for this PC, or an empty string if none has been made.
    QString pendingResetRequest(const QString &machineCode) const;

    // Makes a new reset request, replacing any earlier one, whose reset code then stops working.
    QString newResetRequest(const QString &machineCode);

    // Checks the reset code against the pending request and sets the new password. The request is then used
    // up. Throws Error.
    void resetPassword(const QString &machineCode, const QByteArray &publicKey, const QString &resetCode,
                       const QString &newPassword, const QString &again);

    // --- Rules shared with the screens ---

    static const int kMinPasswordLength = 8;
    static const int kMaxPasswordLength = 256;
    static const int kFailuresBeforeWait = 5;

    // Returns the username trimmed. Throws Error if it is empty, too long or has control characters.
    static QString checkUsername(const QString &username);
    // Throws Error if the password breaks the rules of FR-A1 or the two entries differ.
    static void checkNewPassword(const QString &username, const QString &password, const QString &again);

private:
    struct Row
    {
        QString username;
        QString passwordHash;
        int failedCount;
        QDateTime lastFailedAt;
        QString resetNonce;
    };

    Row load() const;
    int remainingWait(const Row &row, const QDateTime &now) const;
    Result attempt(const QString *username, const QString &password, int *waitSeconds, const char *successAction);

    Database &m_db;
    AuditLog &m_audit;
    Settings &m_settings;
    const Clock &m_clock;
};

} // namespace rm

#endif
