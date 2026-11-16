#include "account.h"

#include "audit.h"
#include "clock.h"
#include "db/database.h"
#include "error.h"
#include "licence/crypto.h"
#include "licence/licence.h"
#include "settings.h"

namespace rm {

const int AccountService::kMinPasswordLength;
const int AccountService::kMaxPasswordLength;
const int AccountService::kFailuresBeforeWait;

namespace {

const int kFirstWaitSeconds = 30;
const int kMaxWaitSeconds = 15 * 60;

bool sameUsername(const QString &a, const QString &b)
{
    return a.trimmed().compare(b.trimmed(), Qt::CaseInsensitive) == 0;
}

} // namespace

AccountService::AccountService(Database &db, AuditLog &audit, Settings &settings, const Clock &clock)
    : m_db(db)
    , m_audit(audit)
    , m_settings(settings)
    , m_clock(clock)
{
}

bool AccountService::hasAccount() const
{
    return scalar(m_db, QStringLiteral("SELECT count(*) FROM manager")).toInt() > 0;
}

QString AccountService::checkUsername(const QString &username)
{
    const QString trimmed = username.trimmed();
    if (trimmed.isEmpty())
        throw Error(tr("Enter a username."));
    if (trimmed.size() > 64)
        throw Error(tr("The username can have at most 64 characters."));
    for (int i = 0; i < trimmed.size(); ++i) {
        const QChar::Category category = trimmed.at(i).category();
        if (category == QChar::Other_Control || category == QChar::Other_Format)
            throw Error(tr("The username has characters that can't be used."));
    }
    return trimmed;
}

void AccountService::checkNewPassword(const QString &username, const QString &password, const QString &again)
{
    if (password.size() < kMinPasswordLength)
        throw Error(tr("The password must have at least %1 characters.").arg(kMinPasswordLength));
    if (password.size() > kMaxPasswordLength)
        throw Error(tr("The password can have at most %1 characters.").arg(kMaxPasswordLength));
    if (sameUsername(password, username))
        throw Error(tr("The password can't be the same as the username."));
    if (password != again)
        throw Error(tr("The two passwords are different. Type the same password in both boxes."));
}

void AccountService::createAccount(const NewAccount &account)
{
    if (hasAccount())
        throw Error(tr("The manager account has already been set up."));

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

    Query manager(m_db, QStringLiteral("INSERT INTO manager (id, username, password_hash, created_at, "
                                       "password_changed_at) VALUES (1, :username, :hash, :created, :changed)"));
    manager.bind(QStringLiteral(":username"), username);
    manager.bind(QStringLiteral(":hash"), hash);
    manager.bind(QStringLiteral(":created"), now);
    manager.bind(QStringLiteral(":changed"), now);
    manager.exec();

    m_audit.record(audit::FirstRun,
                   QStringLiteral("Account set up for %1, home currency %2.").arg(username, home.code));
    transaction.commit();
}

AccountService::Row AccountService::load() const
{
    Query query(m_db, QStringLiteral("SELECT username, password_hash, failed_count, last_failed_at, reset_nonce "
                                     "FROM manager WHERE id = 1"));
    query.exec();
    if (!query.next())
        throw Error(tr("The manager account hasn't been set up yet."));
    Row row;
    row.username = query.text(0);
    row.passwordHash = query.text(1);
    row.failedCount = int(query.int64(2));
    row.lastFailedAt = query.isNull(3) ? QDateTime() : fromIsoUtc(query.text(3));
    row.resetNonce = query.isNull(4) ? QString() : query.text(4);
    return row;
}

QString AccountService::username() const
{
    return load().username;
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

int AccountService::secondsToWait() const
{
    return remainingWait(load(), m_clock.nowUtc());
}

AccountService::Result AccountService::signIn(const QString &username, const QString &password, int *waitSeconds)
{
    return attempt(&username, password, waitSeconds, audit::SignedIn);
}

AccountService::Result AccountService::unlock(const QString &password, int *waitSeconds)
{
    return attempt(nullptr, password, waitSeconds, audit::Unlocked);
}

AccountService::Result AccountService::confirmPassword(const QString &password, int *waitSeconds)
{
    return attempt(nullptr, password, waitSeconds, nullptr);
}

AccountService::Result AccountService::attempt(const QString *username, const QString &password, int *waitSeconds,
                                               const char *successAction)
{
    Row row = load();
    const QDateTime now = m_clock.nowUtc();

    if (row.lastFailedAt.isValid() && now < row.lastFailedAt) {
        // The clock was put back. Restart the wait from now, so it can't last until the clock catches up.
        Query query(m_db, QStringLiteral("UPDATE manager SET last_failed_at = :now WHERE id = 1"));
        query.bind(QStringLiteral(":now"), toIsoUtc(now));
        query.exec();
        row.lastFailedAt = now;
    }

    const int remaining = remainingWait(row, now);
    if (remaining > 0) {
        *waitSeconds = remaining;
        return Result::MustWait;
    }

    // The password is checked even when the username is wrong, so both take the same time.
    const bool passwordOk = crypto::verifyPassword(password, row.passwordHash);
    const bool ok = passwordOk && (!username || sameUsername(*username, row.username));

    Transaction transaction(m_db);
    if (ok) {
        execSql(m_db, QStringLiteral("UPDATE manager SET failed_count = 0, last_failed_at = NULL WHERE id = 1"));
        if (successAction)
            m_audit.record(successAction);
        transaction.commit();
        *waitSeconds = 0;
        return Result::Ok;
    }

    const int failures = row.failedCount + 1;
    Query query(m_db, QStringLiteral("UPDATE manager SET failed_count = :count, last_failed_at = :now WHERE id = 1"));
    query.bind(QStringLiteral(":count"), failures);
    query.bind(QStringLiteral(":now"), toIsoUtc(now));
    query.exec();
    // The typed username isn't recorded: it may be a password typed into the wrong box.
    m_audit.record(audit::SignInFailed, QStringLiteral("%1 failed in a row.").arg(failures));
    transaction.commit();
    *waitSeconds = waitSecondsAfter(failures);
    return Result::Wrong;
}

void AccountService::changePassword(const QString &currentPassword, const QString &newPassword,
                                    const QString &again)
{
    const Row row = load();
    if (!crypto::verifyPassword(currentPassword, row.passwordHash))
        throw Error(tr("The current password is wrong."));
    checkNewPassword(row.username, newPassword, again);
    if (newPassword == currentPassword)
        throw Error(tr("The new password is the same as the current one."));

    const QString hash = crypto::hashPassword(newPassword);
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE manager SET password_hash = :hash, password_changed_at = :now "
                                     "WHERE id = 1"));
    query.bind(QStringLiteral(":hash"), hash);
    query.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    query.exec();
    m_audit.record(audit::PasswordChanged);
    transaction.commit();
}

void AccountService::changeUsername(const QString &password, const QString &newUsername)
{
    const Row row = load();
    if (!crypto::verifyPassword(password, row.passwordHash))
        throw Error(tr("The password is wrong."));
    const QString username = checkUsername(newUsername);
    if (username == row.username)
        return;
    if (sameUsername(password, username))
        throw Error(tr("The username can't be the same as the password."));

    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE manager SET username = :username WHERE id = 1"));
    query.bind(QStringLiteral(":username"), username);
    query.exec();
    m_audit.record(audit::UsernameChanged, QStringLiteral("Username changed from %1 to %2.").arg(row.username, username));
    transaction.commit();
}

QString AccountService::pendingResetRequest(const QString &machineCode) const
{
    const Row row = load();
    if (row.resetNonce.isEmpty())
        return QString();
    return licence::makeResetRequest(machineCode, row.resetNonce);
}

QString AccountService::newResetRequest(const QString &machineCode)
{
    load(); // throws if there is no account
    const QString nonce = licence::newResetNonce();
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE manager SET reset_nonce = :nonce, reset_requested_at = :now WHERE id = 1"));
    query.bind(QStringLiteral(":nonce"), nonce);
    query.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    query.exec();
    m_audit.record(audit::ResetRequested);
    transaction.commit();
    return licence::makeResetRequest(machineCode, nonce);
}

void AccountService::resetPassword(const QString &machineCode, const QByteArray &publicKey, const QString &resetCode,
                                   const QString &newPassword, const QString &again)
{
    const Row row = load();
    if (row.resetNonce.isEmpty())
        throw Error(tr("There is no reset request on this PC. Make a request first."));
    const QString request = licence::makeResetRequest(machineCode, row.resetNonce);
    if (!licence::verifyResetCode(resetCode, request, publicKey))
        throw Error(tr("This reset code doesn't match the current request on this PC. Check that you copied all of "
                       "it, and that it was made for the request code shown."));
    checkNewPassword(row.username, newPassword, again);

    const QString hash = crypto::hashPassword(newPassword);
    Transaction transaction(m_db);
    Query query(m_db, QStringLiteral("UPDATE manager SET password_hash = :hash, password_changed_at = :now, "
                                     "failed_count = 0, last_failed_at = NULL, reset_nonce = NULL, "
                                     "reset_requested_at = NULL WHERE id = 1"));
    query.bind(QStringLiteral(":hash"), hash);
    query.bind(QStringLiteral(":now"), toIsoUtc(m_clock.nowUtc()));
    query.exec();
    m_audit.record(audit::PasswordReset);
    transaction.commit();
}

} // namespace rm
