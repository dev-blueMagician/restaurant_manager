#include "account.h"
#include "texts.h"

#include "audit.h"
#include "clock.h"
#include "db/database.h"
#include "error.h"
#include "licence/crypto.h"
#include "licence/licence.h"
#include "settings.h"

namespace rm {

namespace {

// The setting holding what clerks may use, as codes separated by commas.
const char kClerkAccess[] = "clerk_access";

} // namespace

const int AccountService::kMinPasswordLength;
const int AccountService::kMaxPasswordLength;
const int AccountService::kFailuresBeforeWait;

namespace {

const int kFirstWaitSeconds = 30;
const int kMaxWaitSeconds = 15 * 60;

const char kSelectUser[] = "SELECT id, username, role, active, password_hash, failed_count, last_failed_at, "
                           "reset_nonce FROM users ";

bool sameUsername(const QString &a, const QString &b)
{
    return a.trimmed().compare(b.trimmed(), Qt::CaseInsensitive) == 0;
}

Role roleFromCode(const QString &code)
{
    return code == QLatin1String("clerk") ? Role::Clerk : Role::Admin;
}

// A password hash to check against when the username doesn't exist, so a wrong username takes as long as a wrong
// password and doesn't give away which usernames there are.
const QString &dummyHash()
{
    static const QString hash = crypto::hashPassword(QStringLiteral("no such user, no such password"));
    return hash;
}

} // namespace

QString roleName(Role role)
{
    return role == Role::Clerk ? T("account.role_clerk") : T("account.role_admin");
}

QString roleCode(Role role)
{
    return role == Role::Clerk ? QStringLiteral("clerk") : QStringLiteral("admin");
}

AccountService::AccountService(Database &db, AuditLog &audit, Settings &settings, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_settings(settings)
    , m_clock(clock)
{
}

bool AccountService::hasAccount() const
{
    return scalar(m_db, QStringLiteral("SELECT count(*) FROM users")).toInt() > 0;
}

QString AccountService::checkUsername(const QString &username)
{
    const QString trimmed = username.trimmed();
    if (trimmed.isEmpty())
        throw Error(T("account.enter_username"));
    if (trimmed.size() > 64)
        throw Error(T("account.username_can_have_at_most"));
    for (int i = 0; i < trimmed.size(); ++i) {
        const QChar::Category category = trimmed.at(i).category();
        if (category == QChar::Other_Control || category == QChar::Other_Format)
            throw Error(T("account.username_has_characters_that_can"));
    }
    return trimmed;
}

void AccountService::checkNewPassword(const QString &username, const QString &password, const QString &again)
{
    if (password.size() < kMinPasswordLength)
        throw Error(T("account.password_must_have_at_least").arg(kMinPasswordLength));
    if (password.size() > kMaxPasswordLength)
        throw Error(T("account.password_can_have_at_most").arg(kMaxPasswordLength));
    if (sameUsername(password, username))
        throw Error(T("account.password_can_t_be_same"));
    if (password != again)
        throw Error(T("account.two_passwords_are_different_type"));
}

void AccountService::checkNameFree(const QString &username, qint64 exceptId) const
{
    Query q(m_db, QStringLiteral("SELECT count(*) FROM users WHERE username = :name COLLATE NOCASE AND id <> :id"));
    q.bind(QStringLiteral(":name"), username);
    q.bind(QStringLiteral(":id"), exceptId);
    q.exec();
    if (q.next() && q.int64(0) > 0)
        throw Error(T("account.username_taken").arg(username));
}

void AccountService::createAccount(const NewAccount &account)
{
    if (hasAccount())
        throw Error(T("account.manager_account_has_already_been"));

    const QString restaurantName = Settings::checkRestaurantName(account.restaurantName);
    Currency home = account.homeCurrency;
    validateCurrency(&home);
    const QString username = checkUsername(account.username);
    checkNewPassword(username, account.password, account.passwordAgain);

    const QString hash = crypto::hashPassword(account.password); // slow, so done before the transaction
    const QString now = toIsoUtc(m_clock.nowUtc());

    Transaction transaction(m_db);

    Query currency(m_db, QStringLiteral("INSERT INTO currencies (code, name, symbol, decimals, is_home, active, "
                                        "created_at) VALUES (:code, :name, :symbol, :decimals, 1, 1, :now)"));
    currency.bind(QStringLiteral(":code"), home.code);
    currency.bind(QStringLiteral(":name"), home.name);
    currency.bind(QStringLiteral(":symbol"), home.symbol);
    currency.bind(QStringLiteral(":decimals"), home.decimals);
    currency.bind(QStringLiteral(":now"), now);
    currency.exec();

    m_settings.setValue(setting::RestaurantName, restaurantName);

    Query user(m_db, QStringLiteral("INSERT INTO users (username, role, password_hash, created_at, password_changed_at) "
                                    "VALUES (:username, 'admin', :hash, :created, :changed)"));
    user.bind(QStringLiteral(":username"), username);
    user.bind(QStringLiteral(":hash"), hash);
    user.bind(QStringLiteral(":created"), now);
    user.bind(QStringLiteral(":changed"), now);
    user.exec();
    Row row;
    row.id = user.lastInsertId();
    row.username = username;
    row.role = Role::Admin;
    signInAs(row);

    m_audit.record(audit::FirstRun,
                   QStringLiteral("Account set up for %1, home currency %2.").arg(username, home.code));
    transaction.commit();
}

namespace {

void readRow(const Query &q, qint64 *id, QString *username, Role *role, bool *active, QString *hash, int *failed,
             QDateTime *lastFailed, QString *nonce)
{
    *id = q.int64(0);
    *username = q.text(1);
    *role = roleFromCode(q.text(2));
    *active = q.int64(3) != 0;
    *hash = q.text(4);
    *failed = int(q.int64(5));
    *lastFailed = q.isNull(6) ? QDateTime() : fromIsoUtc(q.text(6));
    *nonce = q.isNull(7) ? QString() : q.text(7);
}

} // namespace

bool AccountService::find(const QString &username, Row *row) const
{
    Query q(m_db, QString::fromLatin1(kSelectUser) + QStringLiteral("WHERE username = :name COLLATE NOCASE"));
    q.bind(QStringLiteral(":name"), username.trimmed());
    q.exec();
    if (!q.next())
        return false;
    readRow(q, &row->id, &row->username, &row->role, &row->active, &row->passwordHash, &row->failedCount,
            &row->lastFailedAt, &row->resetNonce);
    return true;
}

AccountService::Row AccountService::load(qint64 id) const
{
    Query q(m_db, QString::fromLatin1(kSelectUser) + QStringLiteral("WHERE id = :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    if (!q.next())
        throw Error(T("account.manager_account_hasn_t_been"));
    Row row;
    readRow(q, &row.id, &row.username, &row.role, &row.active, &row.passwordHash, &row.failedCount, &row.lastFailedAt,
            &row.resetNonce);
    return row;
}

void AccountService::signInAs(const Row &row)
{
    m_current.id = row.id;
    m_current.username = row.username;
    m_current.role = row.role;
    m_current.active = row.active;
    m_audit.setUser(row.username);
}

int AccountService::waitSecondsAfter(int failures)
{
    if (failures < kFailuresBeforeWait)
        return 0;
    const int doublings = failures - kFailuresBeforeWait;
    if (doublings >= 5) // 30 * 2^5 = 960, past the limit
        return kMaxWaitSeconds;
    return qMin(kMaxWaitSeconds, kFirstWaitSeconds << doublings);
}

int AccountService::remainingWait(const Row &row, const QDateTime &now) const
{
    const int wait = waitSecondsAfter(row.failedCount);
    if (wait == 0 || !row.lastFailedAt.isValid())
        return 0;
    const qint64 elapsed = row.lastFailedAt.secsTo(now);
    if (elapsed < 0) // the clock was put back: count the wait from now
        return wait;
    return int(qMax<qint64>(0, wait - elapsed));
}

int AccountService::secondsToWait(const QString &username) const
{
    Row row;
    if (!find(username, &row))
        return 0;
    return remainingWait(row, m_clock.nowUtc());
}

int AccountService::secondsToWait() const
{
    if (!isSignedIn())
        return 0;
    return remainingWait(load(m_current.id), m_clock.nowUtc());
}

AccountService::Result AccountService::signIn(const QString &username, const QString &password, int *waitSeconds)
{
    Row row;
    if (!find(username, &row)) {
        crypto::verifyPassword(password, dummyHash());
        m_audit.record(audit::SignInFailed, QStringLiteral("An unknown username was used."));
        *waitSeconds = 0;
        return Result::Wrong;
    }
    const Result result = attempt(row, password, waitSeconds, nullptr);
    if (result == Result::Ok) {
        signInAs(row);
        m_audit.record(audit::SignedIn);
    }
    return result;
}

AccountService::Result AccountService::unlock(const QString &password, int *waitSeconds)
{
    if (!isSignedIn())
        throw Error(T("account.manager_account_hasn_t_been"));
    return attempt(load(m_current.id), password, waitSeconds, audit::Unlocked);
}

AccountService::Result AccountService::confirmPassword(const QString &password, int *waitSeconds)
{
    if (!isSignedIn())
        throw Error(T("account.manager_account_hasn_t_been"));
    return attempt(load(m_current.id), password, waitSeconds, nullptr);
}

void AccountService::signOut()
{
    if (!isSignedIn())
        return;
    m_audit.record(audit::SignedOut);
    m_current = User();
    m_audit.setUser(QString());
}

AccountService::Result AccountService::attempt(Row row, const QString &password, int *waitSeconds,
                                               const char *successAction)
{
    const QDateTime now = m_clock.nowUtc();
    if (row.lastFailedAt.isValid() && now < row.lastFailedAt) {
        // The clock was put back. Restart the wait from now, so it can't last until the clock catches up.
        Query query(m_db, QStringLiteral("UPDATE users SET last_failed_at = :now WHERE id = :id"));
        query.bind(QStringLiteral(":now"), toIsoUtc(now));
        query.bind(QStringLiteral(":id"), row.id);
        query.exec();
        row.lastFailedAt = now;
    }

    const int remaining = remainingWait(row, now);
    if (remaining > 0) {
        *waitSeconds = remaining;
        return Result::MustWait;
    }

    const bool ok = crypto::verifyPassword(password, row.passwordHash) && row.active;

    Transaction transaction(m_db);
    if (ok) {
        Query reset(m_db, QStringLiteral("UPDATE users SET failed_count = 0, last_failed_at = NULL WHERE id = :id"));
        reset.bind(QStringLiteral(":id"), row.id);
        reset.exec();
        if (successAction)
            m_audit.record(successAction);
        transaction.commit();
        *waitSeconds = 0;
        return Result::Ok;
    }

    const int failures = row.failedCount + 1;
    Query query(m_db, QStringLiteral("UPDATE users SET failed_count = :count, last_failed_at = :now WHERE id = :id"));
    query.bind(QStringLiteral(":count"), failures);
    query.bind(QStringLiteral(":now"), toIsoUtc(now));
    query.bind(QStringLiteral(":id"), row.id);
    query.exec();
    m_audit.record(audit::SignInFailed, QStringLiteral("%1 failed in a row for %2.").arg(failures).arg(row.username));
    transaction.commit();
    *waitSeconds = waitSecondsAfter(failures);
    return Result::Wrong;
}

void AccountService::changePassword(const QString &currentPassword, const QString &newPassword,
                                    const QString &again)
{
    if (!isSignedIn())
        throw Error(T("account.manager_account_hasn_t_been"));
    const Row row = load(m_current.id);
    if (!crypto::verifyPassword(currentPassword, row.passwordHash))
        throw Error(T("account.current_password_is_wrong"));
    checkNewPassword(row.username, newPassword, again);
    if (newPassword == currentPassword)
        throw Error(T("account.new_password_is_same_as"));

    const QString hash = crypto::hashPassword(newPassword);
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE users SET password_hash = :hash, password_changed_at = :now WHERE id = :id"));
    query.bind(QStringLiteral(":hash"), hash);
    query.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    query.bind(QStringLiteral(":id"), row.id);
    query.exec();
    m_audit.record(audit::PasswordChanged);
    transaction.commit();
}

void AccountService::changeUsername(const QString &password, const QString &newUsername)
{
    if (!isSignedIn())
        throw Error(T("account.manager_account_hasn_t_been"));
    const Row row = load(m_current.id);
    if (!crypto::verifyPassword(password, row.passwordHash))
        throw Error(T("account.password_is_wrong"));
    const QString username = checkUsername(newUsername);
    if (username == row.username)
        return;
    if (sameUsername(password, username))
        throw Error(T("account.username_can_t_be_same"));
    checkNameFree(username, row.id);

    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE users SET username = :username WHERE id = :id"));
    query.bind(QStringLiteral(":username"), username);
    query.bind(QStringLiteral(":id"), row.id);
    query.exec();
    m_audit.record(audit::UsernameChanged, QStringLiteral("Username changed from %1 to %2.").arg(row.username, username));
    m_current.username = username;
    m_audit.setUser(username);
    transaction.commit();
}

// --- Managing users ---

void AccountService::requireAdmin() const
{
    if (!isAdmin())
        throw Error(T("account.only_admin"));
}

QList<User> AccountService::users(bool includeInactive) const
{
    QString sql = QStringLiteral("SELECT id, username, role, active FROM users ");
    if (!includeInactive)
        sql += QStringLiteral("WHERE active = 1 ");
    sql += QStringLiteral("ORDER BY role = 'clerk', username COLLATE NOCASE");
    Query q(m_db, sql);
    q.exec();
    QList<User> result;
    while (q.next()) {
        User u;
        u.id = q.int64(0);
        u.username = q.text(1);
        u.role = roleFromCode(q.text(2));
        u.active = q.int64(3) != 0;
        result << u;
    }
    return result;
}

User AccountService::user(qint64 id) const
{
    const Row row = load(id);
    User u;
    u.id = row.id;
    u.username = row.username;
    u.role = row.role;
    u.active = row.active;
    return u;
}

qint64 AccountService::addUser(const QString &username, Role role, const QString &password, const QString &again)
{
    requireAdmin();
    const QString name = checkUsername(username);
    checkNameFree(name, 0);
    checkNewPassword(name, password, again);
    const QString hash = crypto::hashPassword(password);
    const QString now = toIsoUtc(m_clock.nowUtc());
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("INSERT INTO users (username, role, password_hash, created_at, password_changed_at) "
                                 "VALUES (:username, :role, :hash, :created, :changed)"));
    q.bind(QStringLiteral(":username"), name);
    q.bind(QStringLiteral(":role"), roleCode(role));
    q.bind(QStringLiteral(":hash"), hash);
    q.bind(QStringLiteral(":created"), now);
    q.bind(QStringLiteral(":changed"), now);
    q.exec();
    const qint64 id = q.lastInsertId();
    m_audit.record(audit::UserChanged, QStringLiteral("Added %1, %2.").arg(name, roleCode(role)), QStringLiteral("user"), id);
    transaction.commit();
    return id;
}

namespace {

int activeAdminsOtherThan(const Database &db, qint64 id)
{
    Query q(db, QStringLiteral("SELECT count(*) FROM users WHERE role = 'admin' AND active = 1 AND id <> :id"));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    return q.next() ? int(q.int64(0)) : 0;
}

} // namespace

void AccountService::setRole(qint64 id, Role role)
{
    requireAdmin();
    const Row row = load(id);
    if (row.role == role)
        return;
    if (role == Role::Clerk && row.active && activeAdminsOtherThan(m_db, id) == 0)
        throw Error(T("account.last_admin"));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE users SET role = :role WHERE id = :id"));
    q.bind(QStringLiteral(":role"), roleCode(role));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::UserChanged, QStringLiteral("%1 is now %2.").arg(row.username, roleCode(role)),
                   QStringLiteral("user"), id);
    if (id == m_current.id)
        m_current.role = role;
    transaction.commit();
}

void AccountService::setUserPassword(qint64 id, const QString &password, const QString &again)
{
    requireAdmin();
    const Row row = load(id);
    checkNewPassword(row.username, password, again);
    const QString hash = crypto::hashPassword(password);
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE users SET password_hash = :hash, password_changed_at = :now, failed_count = 0, "
                                 "last_failed_at = NULL WHERE id = :id"));
    q.bind(QStringLiteral(":hash"), hash);
    q.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::UserChanged, QStringLiteral("New password set for %1.").arg(row.username),
                   QStringLiteral("user"), id);
    transaction.commit();
}

void AccountService::setUserActive(qint64 id, bool active)
{
    requireAdmin();
    const Row row = load(id);
    if (row.active == active)
        return;
    if (!active && id == m_current.id)
        throw Error(T("account.cant_deactivate_yourself"));
    if (!active && row.role == Role::Admin && activeAdminsOtherThan(m_db, id) == 0)
        throw Error(T("account.last_admin"));
    Transaction transaction(m_db);
    Query q(m_db, QStringLiteral("UPDATE users SET active = :active WHERE id = :id"));
    q.bind(QStringLiteral(":active"), active ? 1 : 0);
    q.bind(QStringLiteral(":id"), id);
    q.exec();
    m_audit.record(audit::UserChanged, QStringLiteral("%1 %2.").arg(row.username, active ? QStringLiteral("activated")
                                                                                         : QStringLiteral("deactivated")),
                   QStringLiteral("user"), id);
    transaction.commit();
}

// --- Forgotten password ---

QString AccountService::pendingResetRequest(const QString &username, const QString &machineCode) const
{
    Row row;
    if (!find(username, &row) || row.resetNonce.isEmpty())
        return QString();
    return licence::makeResetRequest(machineCode, row.resetNonce);
}

QString AccountService::newResetRequest(const QString &username, const QString &machineCode)
{
    Row row;
    if (!find(username, &row) || !row.active)
        throw Error(T("account.no_such_user").arg(username.trimmed()));
    if (row.role != Role::Admin)
        throw Error(T("account.clerk_asks_admin"));
    const QString nonce = licence::newResetNonce();
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE users SET reset_nonce = :nonce, reset_requested_at = :now WHERE id = :id"));
    query.bind(QStringLiteral(":nonce"), nonce);
    query.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    query.bind(QStringLiteral(":id"), row.id);
    query.exec();
    m_audit.record(audit::ResetRequested, QStringLiteral("For %1.").arg(row.username));
    transaction.commit();
    return licence::makeResetRequest(machineCode, nonce);
}

void AccountService::resetPassword(const QString &username, const QString &machineCode, const QByteArray &publicKey,
                                   const QString &resetCode, const QString &newPassword, const QString &again)
{
    Row row;
    if (!find(username, &row) || row.resetNonce.isEmpty())
        throw Error(T("account.there_is_no_reset_request"));
    const QString request = licence::makeResetRequest(machineCode, row.resetNonce);
    if (!licence::verifyResetCode(resetCode, request, publicKey))
        throw Error(T("account.this_reset_code_doesn_t"));
    checkNewPassword(row.username, newPassword, again);

    const QString hash = crypto::hashPassword(newPassword);
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE users SET password_hash = :hash, password_changed_at = :now, "
                                     "failed_count = 0, last_failed_at = NULL, reset_nonce = NULL, "
                                     "reset_requested_at = NULL WHERE id = :id"));
    query.bind(QStringLiteral(":hash"), hash);
    query.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    query.bind(QStringLiteral(":id"), row.id);
    query.exec();
    m_audit.record(audit::PasswordReset, QStringLiteral("For %1.").arg(row.username));
    transaction.commit();
}

// --- What clerks may use (FR-U4) ---

QStringList AccountService::clerkPages()
{
    return QStringList() << QStringLiteral("home") << QStringLiteral("sales") << QStringLiteral("customers")
                         << QStringLiteral("stock") << QStringLiteral("recipes") << QStringLiteral("suppliers")
                         << QStringLiteral("purchasing") << QStringLiteral("finance") << QStringLiteral("reports");
}

QStringList AccountService::clerkAbilities()
{
    return QStringList() << QStringLiteral("day_summary") << QStringLiteral("change_prices")
                         << QStringLiteral("earlier_days") << QStringLiteral("void_payments");
}

QStringList AccountService::clerkAccess() const
{
    const QStringList stored =
        m_settings.value(kClerkAccess, QStringLiteral("sales,customers")).split(QLatin1Char(','), QString::SkipEmptyParts);
    QStringList access;
    for (const QString &code : clerkPages() + clerkAbilities()) {
        if (stored.contains(code))
            access << code;
    }
    return access;
}

void AccountService::setClerkAccess(const QStringList &wanted)
{
    if (!isAdmin())
        throw Error(T("account.only_admin"));
    QStringList access;
    bool hasPage = false;
    for (const QString &code : clerkPages() + clerkAbilities()) {
        if (wanted.contains(code)) {
            access << code;
            hasPage = hasPage || clerkPages().contains(code);
        }
    }
    if (!hasPage)
        throw Error(T("account.clerk_needs_a_page"));
    Transaction transaction(m_db);
    m_settings.setValue(kClerkAccess, access.join(QLatin1Char(',')));
    m_audit.record(audit::UserChanged, QStringLiteral("Clerks may now use: %1.").arg(access.join(QStringLiteral(", "))));
    transaction.commit();
}

bool AccountService::may(const QString &what) const
{
    if (!isSignedIn())
        return false;
    return isAdmin() || clerkAccess().contains(what);
}

} // namespace rm
