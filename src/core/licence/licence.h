#ifndef RM_LICENCE_H
#define RM_LICENCE_H

#include <QByteArray>
#include <QString>

// Licence keys (FR-L3) and password reset codes (FR-A5). Both are Ed25519 signatures made with the vendor's
// private key, written as 103 base 32 characters. They sign different messages, so a licence key never works as
// a reset code or the other way round.

namespace rm {
namespace licence {

// Length of a licence key or reset code as text.
const int kSignatureLength = 103;
// Length of a reset request code: 19 machine code characters, 10 random ones and a check character.
const int kResetRequestLength = 30;
const int kResetNonceLength = 10;

// The vendor's public key built into this program (FR-L6), or an empty array if the build only has the
// all-zero placeholder in vendorpublickey.h, in which case no key can be accepted.
QByteArray vendorPublicKey();

// Turns a pasted key into its canonical form: 103 characters, no spaces or dashes. Returns an empty string if
// it can't be a key.
QString normaliseSignature(const QString &text);

// --- Licence keys ---------------------------------------------------------------------------------------

// For the key generator: signs a machine code (as returned by MachineCode::parse()).
QString issueLicenceKey(const QString &machineCode, const QByteArray &secretKey);

// True if the key is the vendor's signature of this machine code. False for an empty public key.
bool verifyLicenceKey(const QString &keyText, const QString &machineCode, const QByteArray &publicKey);

// Reads licence.key. Returns an empty string if the file doesn't exist.
QString readKeyFile(const QString &path);

// Writes licence.key, replacing it safely. Throws Error.
void writeKeyFile(const QString &path, const QString &keyText);

// --- Password reset (FR-A5) -----------------------------------------------------------------------------

// A new random part for a reset request.
QString newResetNonce();

// The reset request code shown to the manager: the machine code without its check character, the nonce, and
// a check character over both.
QString makeResetRequest(const QString &machineCode, const QString &nonce);

// For the key generator: checks a reset request as typed or pasted, and returns it in canonical form together
// with the machine code it contains.
bool parseResetRequest(const QString &text, QString *request, QString *machineCode);

// For the key generator: signs a canonical reset request.
QString issueResetCode(const QString &request, const QByteArray &secretKey);

// True if the code is the vendor's signature of this request.
bool verifyResetCode(const QString &codeText, const QString &request, const QByteArray &publicKey);

} // namespace licence
} // namespace rm

#endif
