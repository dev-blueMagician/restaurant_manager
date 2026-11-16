#include "licence/crypto.h"

#include "error.h"

#include "monocypher-ed25519.h"
#include "monocypher.h"

#include <QCoreApplication>
#include <QStringList>

#include <memory>
#include <new>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <bcrypt.h>
#  ifndef BCRYPT_USE_SYSTEM_PREFERRED_RNG
#    define BCRYPT_USE_SYSTEM_PREFERRED_RNG 0x00000002
#  endif
#else
#  include <QFile>
#endif

namespace rm {
namespace crypto {

namespace {

const char kAlphabet[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

quint32 g_passwordKib = 65536;
quint32 g_passwordPasses = 3;

const uint8_t *bytes(const QByteArray &data)
{
    return reinterpret_cast<const uint8_t *>(data.constData());
}

uint8_t *bytes(QByteArray &data)
{
    return reinterpret_cast<uint8_t *>(data.data());
}

QString base64(const QByteArray &data)
{
    return QString::fromLatin1(data.toBase64(QByteArray::OmitTrailingEquals));
}

} // namespace

QByteArray randomBytes(int count)
{
    QByteArray out(count, '\0');
    if (count == 0)
        return out;
#ifdef Q_OS_WIN
    const NTSTATUS status = BCryptGenRandom(NULL, reinterpret_cast<PUCHAR>(out.data()), ULONG(count),
                                            BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (status < 0)
        throw Error(QCoreApplication::translate("Crypto", "Windows could not supply random numbers."));
#else
    QFile file(QStringLiteral("/dev/urandom"));
    if (!file.open(QIODevice::ReadOnly) || file.read(out.data(), count) != count)
        throw Error(QCoreApplication::translate("Crypto", "The system could not supply random numbers."));
#endif
    return out;
}

QString base32Encode(const QByteArray &data)
{
    QString out;
    out.reserve((data.size() * 8 + 4) / 5);
    quint32 buffer = 0;
    int bits = 0;
    for (int i = 0; i < data.size(); ++i) {
        buffer = (buffer << 8) | quint8(data.at(i));
        bits += 8;
        while (bits >= 5) {
            bits -= 5;
            out += QLatin1Char(kAlphabet[(buffer >> bits) & 31]);
        }
    }
    if (bits > 0)
        out += QLatin1Char(kAlphabet[(buffer << (5 - bits)) & 31]);
    return out;
}

bool base32Decode(const QString &text, int byteCount, QByteArray *out)
{
    if (text.size() != (byteCount * 8 + 4) / 5)
        return false;
    QByteArray result;
    result.reserve(byteCount);
    quint32 buffer = 0;
    int bits = 0;
    for (int i = 0; i < text.size(); ++i) {
        const int value = base32Value(text.at(i));
        if (value < 0)
            return false;
        buffer = (buffer << 5) | quint32(value);
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            result.append(char((buffer >> bits) & 0xFF));
        }
    }
    if (result.size() != byteCount)
        return false;
    if (bits > 0 && (buffer & ((1u << bits) - 1)) != 0)
        return false;
    *out = result;
    return true;
}

int base32Value(QChar ch)
{
    ushort u = ch.toUpper().unicode();
    if (u == 'O')
        u = '0';
    else if (u == 'I' || u == 'L')
        u = '1';
    for (int i = 0; i < 32; ++i) {
        if (ushort(kAlphabet[i]) == u)
            return i;
    }
    return -1;
}

QChar base32Char(int value)
{
    return QLatin1Char(kAlphabet[value & 31]);
}

QString normaliseCode(const QString &text)
{
    QString out;
    out.reserve(text.size());
    for (int i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (ch.isSpace() || ch == QLatin1Char('-'))
            continue;
        const int value = base32Value(ch);
        if (value < 0)
            return QString();
        out += base32Char(value);
    }
    return out;
}

QByteArray blake2b(const QByteArray &data, int hashSize)
{
    QByteArray hash(hashSize, '\0');
    crypto_blake2b(bytes(hash), size_t(hashSize), bytes(data), size_t(data.size()));
    return hash;
}

KeyPair ed25519KeyPair(const QByteArray &seed)
{
    if (seed.size() != 32)
        throw Error(QCoreApplication::translate("Crypto", "A key seed must be 32 bytes."));
    QByteArray seedCopy(seed.constData(), 32); // Monocypher wipes the seed it is given
    KeyPair pair;
    pair.secretKey = QByteArray(64, '\0');
    pair.publicKey = QByteArray(32, '\0');
    crypto_ed25519_key_pair(bytes(pair.secretKey), bytes(pair.publicKey), bytes(seedCopy));
    return pair;
}

QByteArray ed25519Sign(const QByteArray &secretKey, const QByteArray &message)
{
    if (secretKey.size() != 64)
        throw Error(QCoreApplication::translate("Crypto", "A secret key must be 64 bytes."));
    QByteArray signature(64, '\0');
    crypto_ed25519_sign(bytes(signature), bytes(secretKey), bytes(message), size_t(message.size()));
    return signature;
}

bool ed25519Verify(const QByteArray &signature, const QByteArray &publicKey, const QByteArray &message)
{
    if (signature.size() != 64 || publicKey.size() != 32)
        return false;
    return crypto_ed25519_check(bytes(signature), bytes(publicKey), bytes(message), size_t(message.size())) == 0;
}

QByteArray argon2id(const QByteArray &password, const QByteArray &salt, quint32 kib, quint32 passes,
                    int hashSize, const QByteArray &key, const QByteArray &ad, quint32 lanes)
{
    if (lanes < 1 || kib < 8 * lanes || passes < 1 || hashSize < 4 || salt.size() < 8)
        throw Error(QCoreApplication::translate("Crypto", "The password hashing settings are not valid."));

    const size_t workSize = size_t(kib) * 1024;
    std::unique_ptr<uint8_t[]> work(new (std::nothrow) uint8_t[workSize]);
    if (!work)
        throw Error(QCoreApplication::translate("Crypto", "There isn't enough memory to check the password."));

    crypto_argon2_config config;
    config.algorithm = CRYPTO_ARGON2_ID;
    config.nb_blocks = kib;
    config.nb_passes = passes;
    config.nb_lanes = lanes;

    crypto_argon2_inputs inputs;
    inputs.pass = bytes(password);
    inputs.pass_size = uint32_t(password.size());
    inputs.salt = bytes(salt);
    inputs.salt_size = uint32_t(salt.size());

    crypto_argon2_extras extras = crypto_argon2_no_extras;
    if (!key.isEmpty()) {
        extras.key = bytes(key);
        extras.key_size = uint32_t(key.size());
    }
    if (!ad.isEmpty()) {
        extras.ad = bytes(ad);
        extras.ad_size = uint32_t(ad.size());
    }

    QByteArray hash(hashSize, '\0');
    crypto_argon2(bytes(hash), uint32_t(hashSize), work.get(), config, inputs, extras);
    crypto_wipe(work.get(), workSize);
    return hash;
}

void setPasswordCost(quint32 kib, quint32 passes)
{
    g_passwordKib = kib;
    g_passwordPasses = passes;
}

QByteArray secretBytes(const QString &text)
{
    return text.normalized(QString::NormalizationForm_C).toUtf8();
}

QString hashPassword(const QString &password)
{
    const QByteArray salt = randomBytes(16);
    QByteArray secret = secretBytes(password);
    const QByteArray hash = argon2id(secret, salt, g_passwordKib, g_passwordPasses, 32);
    wipe(&secret);
    return QStringLiteral("$argon2id$v=19$m=%1,t=%2,p=1$%3$%4")
        .arg(g_passwordKib)
        .arg(g_passwordPasses)
        .arg(base64(salt), base64(hash));
}

bool verifyPassword(const QString &password, const QString &encoded)
{
    // "", "argon2id", "v=19", "m=..,t=..,p=..", salt, hash
    const QStringList parts = encoded.split(QLatin1Char('$'));
    if (parts.size() != 6 || !parts.at(0).isEmpty() || parts.at(1) != QLatin1String("argon2id")
        || parts.at(2) != QLatin1String("v=19"))
        return false;

    quint32 kib = 0, passes = 0, lanes = 0;
    const QStringList params = parts.at(3).split(QLatin1Char(','));
    if (params.size() != 3)
        return false;
    for (const QString &param : params) {
        bool ok = false;
        const quint32 value = param.mid(2).toUInt(&ok);
        if (!ok)
            return false;
        if (param.startsWith(QLatin1String("m=")))
            kib = value;
        else if (param.startsWith(QLatin1String("t=")))
            passes = value;
        else if (param.startsWith(QLatin1String("p=")))
            lanes = value;
        else
            return false;
    }
    // Bounds that keep a damaged or tampered row from asking for absurd amounts of memory or time.
    if (lanes < 1 || lanes > 16 || kib < 8 * lanes || kib > 1024 * 1024 || passes < 1 || passes > 64)
        return false;

    const QByteArray salt = QByteArray::fromBase64(parts.at(4).toLatin1());
    const QByteArray expected = QByteArray::fromBase64(parts.at(5).toLatin1());
    if (salt.size() < 8 || expected.size() < 16 || expected.size() > 64)
        return false;

    QByteArray secret = secretBytes(password);
    const QByteArray actual = argon2id(secret, salt, kib, passes, expected.size(), QByteArray(), QByteArray(), lanes);
    wipe(&secret);
    return constantTimeEqual(actual, expected);
}

void wipe(QByteArray *data)
{
    if (!data->isEmpty())
        crypto_wipe(data->data(), size_t(data->size()));
    data->clear();
}

bool constantTimeEqual(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size())
        return false;
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a.at(i) ^ b.at(i));
    return diff == 0;
}

} // namespace crypto
} // namespace rm
