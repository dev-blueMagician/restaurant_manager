#include "licence/vendorkeyfile.h"

#include "error.h"
#include "licence/crypto.h"

#include "monocypher.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace rm {
namespace licence {

namespace {

const char kMagic[] = "RMVENDK1";
const int kMagicSize = 8;
const int kHeaderSize = kMagicSize + 4 + 4 + 16 + 24 + 32; // 88: everything the MAC authenticates
const int kMacSize = 16;
const int kSeedSize = 32;
const int kFileSize = kHeaderSize + kMacSize + kSeedSize; // 136

void appendU32(QByteArray *out, quint32 value)
{
    for (int shift = 0; shift < 32; shift += 8)
        out->append(char((value >> shift) & 0xFF));
}

quint32 readU32(const QByteArray &data, int offset)
{
    quint32 value = 0;
    for (int i = 3; i >= 0; --i)
        value = (value << 8) | quint8(data.at(offset + i));
    return value;
}

const uint8_t *u8(const QByteArray &data, int offset = 0)
{
    return reinterpret_cast<const uint8_t *>(data.constData()) + offset;
}

} // namespace

const quint32 VendorKeyFile::kDefaultKib;
const quint32 VendorKeyFile::kDefaultPasses;

VendorKey::VendorKey(const QByteArray &secretKey, const QByteArray &publicKey)
    : m_secretKey(secretKey.constData(), secretKey.size())
    , m_publicKey(publicKey)
{
}

VendorKey::~VendorKey()
{
    crypto::wipe(&m_secretKey);
}

QByteArray VendorKeyFile::create(const QString &path, const QString &passphrase, quint32 kib, quint32 passes)
{
    if (passphrase.size() < kMinPassphraseLength)
        throw Error(tr("The passphrase must have at least %1 characters.").arg(kMinPassphraseLength));
    if (QFileInfo::exists(path))
        throw Error(tr("%1 already exists. A key file is never overwritten, because that would lose the key in it.")
                        .arg(QDir::toNativeSeparators(path)));

    QByteArray seed = crypto::randomBytes(kSeedSize);
    crypto::KeyPair pair = crypto::ed25519KeyPair(seed);
    crypto::wipe(&pair.secretKey);

    const QByteArray salt = crypto::randomBytes(16);
    const QByteArray nonce = crypto::randomBytes(24);
    QByteArray secret = crypto::secretBytes(passphrase);
    QByteArray key = crypto::argon2id(secret, salt, kib, passes, 32);
    crypto::wipe(&secret);

    QByteArray header(kMagic, kMagicSize);
    appendU32(&header, kib);
    appendU32(&header, passes);
    header += salt;
    header += nonce;
    header += pair.publicKey;
    Q_ASSERT(header.size() == kHeaderSize);

    QByteArray mac(kMacSize, '\0');
    QByteArray cipher(kSeedSize, '\0');
    crypto_aead_lock(reinterpret_cast<uint8_t *>(cipher.data()), reinterpret_cast<uint8_t *>(mac.data()), u8(key),
                     u8(nonce), u8(header), size_t(header.size()), u8(seed), size_t(seed.size()));
    crypto::wipe(&key);
    crypto::wipe(&seed);

    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        throw Error(tr("The key file can't be saved: %1").arg(file.errorString()));
    file.write(header + mac + cipher);
    if (!file.commit())
        throw Error(tr("The key file can't be saved: %1").arg(file.errorString()));
    return pair.publicKey;
}

VendorKey *VendorKeyFile::open(const QString &path, const QString &passphrase)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        throw Error(tr("The key file can't be opened: %1").arg(file.errorString()));
    const QByteArray data = file.read(kFileSize + 1);
    if (data.size() != kFileSize || !data.startsWith(QByteArray(kMagic, kMagicSize)))
        throw Error(tr("This is not a Restaurant Manager vendor key file."));

    const quint32 kib = readU32(data, kMagicSize);
    const quint32 passes = readU32(data, kMagicSize + 4);
    if (kib < 8 || kib > 4u * 1024 * 1024 || passes < 1 || passes > 64)
        throw Error(tr("The key file is damaged."));
    const QByteArray salt = data.mid(kMagicSize + 8, 16);
    const QByteArray nonce = data.mid(kMagicSize + 24, 24);
    const QByteArray storedPublicKey = data.mid(kMagicSize + 48, 32);
    const QByteArray header = data.left(kHeaderSize);

    QByteArray secret = crypto::secretBytes(passphrase);
    QByteArray key = crypto::argon2id(secret, salt, kib, passes, 32);
    crypto::wipe(&secret);

    QByteArray seed(kSeedSize, '\0');
    const int failed = crypto_aead_unlock(reinterpret_cast<uint8_t *>(seed.data()), u8(data, kHeaderSize), u8(key),
                                          u8(nonce), u8(header), size_t(header.size()),
                                          u8(data, kHeaderSize + kMacSize), size_t(kSeedSize));
    crypto::wipe(&key);
    if (failed)
        throw Error(tr("The passphrase is wrong, or the key file is damaged."));

    crypto::KeyPair pair = crypto::ed25519KeyPair(seed);
    crypto::wipe(&seed);
    if (pair.publicKey != storedPublicKey) {
        crypto::wipe(&pair.secretKey);
        throw Error(tr("The key file is damaged."));
    }
    VendorKey *result = new VendorKey(pair.secretKey, pair.publicKey);
    crypto::wipe(&pair.secretKey);
    return result;
}

QString publicKeyLine(const QByteArray &publicKey)
{
    return QStringLiteral("#define RM_VENDOR_PUBLIC_KEY \"%1\"").arg(QString::fromLatin1(publicKey.toHex()));
}

} // namespace licence
} // namespace rm
