#ifndef RM_ACCOUNT_H
#define RM_ACCOUNT_H

#include "money.h"

#include <QDateTime>
#include <QList>
#include <QString>

namespace rm {

class AuditLog;
class Clock;
class Database;
class Settings;

// FR-U1: an admin can do everything; a clerk enters bills and takes customer payments (FR-U4).
enum class Role { Admin, Clerk };

QString roleName(Role role); // "Admin"
QString roleCode(Role role); // "admin", as stored

struct User
{
    qint64 id = 0;
    QString username;
    Role role = Role::Admin;
    bool active = true;

    bool isAdmin() const { return role == Role::Admin; }
};

// User accounts, signing in and security (section 3, section 15.2).
class AccountService
{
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

    // True once first run has made the first admin.
    bool hasAccount() const;

    // Makes the first admin, the home currency and the restaurant name in one step, and signs the admin in.
    // Throws Error with a message for the manager if anything is wrong.
    void createAccount(const NewAccount &account);

    // --- Who is signed in ---

    bool isSignedIn() const { return m_current.id != 0; }
    User currentUser() const { return m_current; }
    bool isAdmin() const { return isSignedIn() && m_current.isAdmin(); }
    // The signed-in user's username, or an empty string.
    QString username() const { return m_current.username; }

    // --- What clerks may use (FR-U4), chosen by an admin ---

    // The pages a clerk can be given, in the order of the navigation: "home", "sales", "customers", "stock",
    // "recipes", "suppliers", "purchasing", "finance" and "reports". Settings is for admins only.
    static QStringList clerkPages();
    // What else a clerk can be allowed: "day_summary" (the day summary of Daily sales), "change_prices" (change the
    // prices on a bill), "earlier_days" (enter and change bills of earlier days) and "void_payments" (void customer
    // payments and deactivate customers).
    static QStringList clerkAbilities();
    // What clerks may use. Until an admin chooses, the bills and customers pages and nothing else.
    QStringList clerkAccess() const;
    // Admins only. Unknown codes are left out; at least one page is needed. Throws Error.
    void setClerkAccess(const QStringList &access);
    // Whether the signed-in user may use a page or do a thing, by its code: an admin everything, a clerk what
    // clerkAccess() gives, and no one who isn't signed in.
    bool may(const QString &what) const;

    // --- Signing in (FR-A2, FR-U3) and unlocking (FR-A3) ---

    enum class Result { Ok, Wrong, MustWait };

    // Checks the username (ignoring case) and password, and signs the user in. Failures are counted per user:
    // after 5 in a row, every further try must wait (see waitSecondsAfter()); tries made while waiting are refused
    // without being checked. A deactivated user can't sign in. *waitSeconds is set to the wait now in force, or 0.
    Result signIn(const QString &username, const QString &password, int *waitSeconds);

    // The same, for the lock screen, which asks for the signed-in user's password. Shares the failure count.
    Result unlock(const QString &password, int *waitSeconds);

    // The same again, for actions that ask for the password once more, such as a restore (section 10). Success
    // isn't written to the audit log; the action is.
    Result confirmPassword(const QString &password, int *waitSeconds);

    // FR-U3: the user is signed out; another can sign in.
    void signOut();

    // Seconds before the user (or the signed-in user) may try again, or 0.
    int secondsToWait(const QString &username) const;
    int secondsToWait() const;

    // 0 for fewer than 5 failures, then 30 seconds, doubling with each failure, up to 15 minutes.
    static int waitSecondsAfter(int failures);

    // --- Changing one's own account (FR-A4) ---

    void changePassword(const QString &currentPassword, const QString &newPassword, const QString &again);
    void changeUsername(const QString &password, const QString &newUsername);

    // --- Managing users (FR-U2): admins only; they throw Error for anyone else ---

    // Admins first, then by username.
    QList<User> users(bool includeInactive = true) const;
    User user(qint64 id) const;
    qint64 addUser(const QString &username, Role role, const QString &password, const QString &again);
    // There is always at least one active admin: making the last one a clerk, or deactivating them, is refused.
    void setRole(qint64 id, Role role);
    // Sets a new password for another user, for example a clerk who forgot theirs (FR-U6).
    void setUserPassword(qint64 id, const QString &password, const QString &again);
    void setUserActive(qint64 id, bool active);

    // --- Forgotten password of an admin (FR-A5, FR-U6) ---

    // The admin's pending reset request code for this PC, or an empty string if none has been made.
    QString pendingResetRequest(const QString &username, const QString &machineCode) const;

    // Makes a new reset request for the admin, replacing any earlier one, whose reset code then stops working.
    // Throws Error for a clerk, who asks an admin instead (FR-U6).
    QString newResetRequest(const QString &username, const QString &machineCode);

    // Checks the reset code against the admin's pending request and sets the new password. The request is then used
    // up. Throws Error.
    void resetPassword(const QString &username, const QString &machineCode, const QByteArray &publicKey,
                       const QString &resetCode, const QString &newPassword, const QString &again);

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
        qint64 id = 0;
        QString username;
        Role role = Role::Admin;
        bool active = true;
        QString passwordHash;
        int failedCount = 0;
        QDateTime lastFailedAt;
        QString resetNonce;
    };

    bool find(const QString &username, Row *row) const;
    Row load(qint64 id) const;
    int remainingWait(const Row &row, const QDateTime &now) const;
    Result attempt(Row row, const QString &password, int *waitSeconds, const char *successAction);
    void requireAdmin() const;
    void checkNameFree(const QString &username, qint64 exceptId) const;
    void signInAs(const Row &row);

    Database &m_db;
    AuditLog &m_audit;
    Settings &m_settings;
    const Clock &m_clock;
    User m_current;
};

} // namespace rm

#endif
