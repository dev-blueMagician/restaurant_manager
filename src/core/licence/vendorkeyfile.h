#ifndef RM_VENDORKEYFILE_H
#define RM_VENDORKEYFILE_H

#include <QByteArray>
#include <QCoreApplication>
#include <QString>

// The key generator's private key file (FR-L5). The Ed25519 seed is encrypted with XChaCha20-Poly1305 under a
// key derived from the vendor's passphrase with Argon2id. The file is 136 bytes:
//
//   magic "RMVENDK1" | Argon2 KiB (u32 LE) | Argon2 passes (u32 LE) | salt (16) | nonce (24) | public key (32)
//   | MAC (16) | encrypted seed (32)
//
// Everything before the MAC is authenticated, so a changed byte anywhere makes the file fail to open.

namespace rm {
namespace licence {

const int kMinPassphraseLength = 12;

// The vendor's key pair, held in memory while the key generator is unlocked. Wiped when destroyed.
class VendorKey
{
public:
    VendorKey(const QByteArray &secretKey, const QByteArray &publicKey);
    ~VendorKey();

    const QByteArray &secretKey() const { return m_secretKey; }
    const QByteArray &publicKey() const { return m_publicKey; }

private:
    QByteArray m_secretKey;
    QByteArray m_publicKey;

    Q_DISABLE_COPY(VendorKey)
};

class VendorKeyFile
{
    Q_DECLARE_TR_FUNCTIONS(VendorKeyFile)

public:
    // The default Argon2id cost: 256 MiB and 3 passes, a second or two on a normal PC.
    static const quint32 kDefaultKib = 262144;
    static const quint32 kDefaultPasses = 3;

    // Makes a new key pair and saves it to path. Never overwrites an existing file. Returns the public key.
    // Throws Error.
    static QByteArray create(const QString &path, const QString &passphrase, quint32 kib = kDefaultKib,
                             quint32 passes = kDefaultPasses);

    // Decrypts the file. Throws Error if the passphrase is wrong or the file is damaged. The caller owns the
    // result.
    static VendorKey *open(const QString &path, const QString &passphrase);
};

// The public key as hex, in the form vendorpublickey.h expects.
QString publicKeyLine(const QByteArray &publicKey);

} // namespace licence
} // namespace rm

#endif
