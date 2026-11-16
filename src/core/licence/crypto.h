#ifndef RM_CRYPTO_H
#define RM_CRYPTO_H

#include <QByteArray>
#include <QString>

// Thin wrappers over Monocypher (section 13) and Windows' random number generator (NFR-5).

namespace rm {
namespace crypto {

// Cryptographically secure random bytes from BCryptGenRandom. Throws Error if Windows can't supply them.
QByteArray randomBytes(int count);

// Base 32 with Crockford's alphabet: digits and capital letters without I, L, O and U (FR-L1). Bits are
// packed most significant first, with no padding characters.
QString base32Encode(const QByteArray &bytes);

// Decodes exactly byteCount bytes. The text must already be normalised (see normaliseCode()). Fails if the
// length is wrong or the unused bits at the end aren't zero.
bool base32Decode(const QString &text, int byteCount, QByteArray *out);

// The value of one base 32 character, or -1. O counts as 0, and I and L count as 1, as they are easily
// confused when copied by hand.
int base32Value(QChar ch);
QChar base32Char(int value);

// Cleans up a code or key the manager pasted or typed: removes spaces, line breaks and dashes, puts letters
// in capitals and replaces O, I and L with 0, 1 and 1. Returns an empty string if anything else is left
// that isn't in the alphabet.
QString normaliseCode(const QString &text);

QByteArray blake2b(const QByteArray &data, int hashSize);

// Ed25519 (RFC 8032), using Monocypher's SHA-512 variant.
struct KeyPair
{
    QByteArray secretKey; // 64 bytes: the 32-byte seed followed by the public key
    QByteArray publicKey; // 32 bytes
};
KeyPair ed25519KeyPair(const QByteArray &seed);
QByteArray ed25519Sign(const QByteArray &secretKey, const QByteArray &message);
bool ed25519Verify(const QByteArray &signature, const QByteArray &publicKey, const QByteArray &message);

// Argon2id with Monocypher. kib is the memory in KiB (at least 8), lanes the parallelism level.
QByteArray argon2id(const QByteArray &password, const QByteArray &salt, quint32 kib, quint32 passes,
                    int hashSize, const QByteArray &key = QByteArray(), const QByteArray &ad = QByteArray(),
                    quint32 lanes = 1);

// Manager passwords (NFR-5). The result is a PHC string, "$argon2id$v=19$m=65536,t=3,p=1$<salt>$<hash>",
// so the cost can be raised later without breaking existing hashes.
QString hashPassword(const QString &password);
bool verifyPassword(const QString &password, const QString &encoded);

// The Argon2id cost for new password hashes. The default is 64 MiB and 3 passes. Tests lower it.
void setPasswordCost(quint32 kib, quint32 passes);

// The bytes of a password or passphrase: Unicode NFC, then UTF-8, so the same text typed with different input
// methods gives the same bytes.
QByteArray secretBytes(const QString &text);

// Overwrites the bytes. Call it on a QByteArray that isn't shared, or only the copy is wiped.
void wipe(QByteArray *bytes);

bool constantTimeEqual(const QByteArray &a, const QByteArray &b);

} // namespace crypto
} // namespace rm

#endif
