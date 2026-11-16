#include "licence/licence.h"

#include "error.h"
#include "licence/crypto.h"
#include "licence/machinecode.h"
#include "licence/vendorpublickey.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>

namespace rm {
namespace licence {

namespace {

QByteArray licenceMessage(const QString &machineCode)
{
    return QByteArray("RestaurantManager licence v1:") + machineCode.toLatin1();
}

QByteArray resetMessage(const QString &request)
{
    return QByteArray("RestaurantManager password reset v1:") + request.toLatin1();
}

QString encodeSignature(const QByteArray &signature)
{
    return crypto::base32Encode(signature);
}

bool decodeSignature(const QString &text, QByteArray *signature)
{
    const QString normalised = normaliseSignature(text);
    return !normalised.isEmpty() && crypto::base32Decode(normalised, 64, signature);
}

bool isAllZero(const QByteArray &data)
{
    for (int i = 0; i < data.size(); ++i) {
        if (data.at(i) != 0)
            return false;
    }
    return true;
}

} // namespace

QByteArray vendorPublicKey()
{
    const QByteArray key = QByteArray::fromHex(QByteArray(RM_VENDOR_PUBLIC_KEY));
    if (key.size() != 32 || isAllZero(key))
        return QByteArray();
    return key;
}

QString normaliseSignature(const QString &text)
{
    const QString normalised = crypto::normaliseCode(text);
    if (normalised.size() != kSignatureLength)
        return QString();
    return normalised;
}

QString issueLicenceKey(const QString &machineCode, const QByteArray &secretKey)
{
    if (MachineCode::parse(machineCode) != machineCode)
        throw Error(QCoreApplication::translate("Licence", "This is not a valid machine code."));
    return encodeSignature(crypto::ed25519Sign(secretKey, licenceMessage(machineCode)));
}

bool verifyLicenceKey(const QString &keyText, const QString &machineCode, const QByteArray &publicKey)
{
    QByteArray signature;
    if (publicKey.size() != 32 || !decodeSignature(keyText, &signature))
        return false;
    return crypto::ed25519Verify(signature, publicKey, licenceMessage(machineCode));
}

QString readKeyFile(const QString &path)
{
    QFile file(path);
    if (!file.exists())
        return QString();
    if (!file.open(QIODevice::ReadOnly))
        throw Error(QCoreApplication::translate("Licence", "The licence key file can't be read: %1")
                        .arg(file.errorString()));
    return QString::fromUtf8(file.read(4096)).trimmed();
}

void writeKeyFile(const QString &path, const QString &keyText)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        throw Error(QCoreApplication::translate("Licence", "The licence key can't be saved to %1: %2")
                        .arg(QDir::toNativeSeparators(path), file.errorString()));
    file.write(keyText.toUtf8() + "\r\n");
    if (!file.commit())
        throw Error(QCoreApplication::translate("Licence", "The licence key can't be saved to %1: %2")
                        .arg(QDir::toNativeSeparators(path), file.errorString()));
}

QString newResetNonce()
{
    // 7 random bytes give 56 bits, of which the first 50 make the 10 characters.
    return crypto::base32Encode(crypto::randomBytes(7)).left(kResetNonceLength);
}

QString makeResetRequest(const QString &machineCode, const QString &nonce)
{
    const QString body = machineCode.left(MachineCode::kLength - 1) + nonce;
    return body + luhn32CheckCharacter(body);
}

bool parseResetRequest(const QString &text, QString *request, QString *machineCode)
{
    const QString code = crypto::normaliseCode(text);
    if (code.size() != kResetRequestLength || !luhn32IsValid(code))
        return false;
    const QString machineBody = code.left(MachineCode::kLength - 1);
    *request = code;
    *machineCode = machineBody + luhn32CheckCharacter(machineBody);
    return true;
}

QString issueResetCode(const QString &request, const QByteArray &secretKey)
{
    QString canonical, machineCode;
    if (!parseResetRequest(request, &canonical, &machineCode) || canonical != request)
        throw Error(QCoreApplication::translate("Licence", "This is not a valid reset request code."));
    return encodeSignature(crypto::ed25519Sign(secretKey, resetMessage(request)));
}

bool verifyResetCode(const QString &codeText, const QString &request, const QByteArray &publicKey)
{
    QByteArray signature;
    if (publicKey.size() != 32 || !decodeSignature(codeText, &signature))
        return false;
    return crypto::ed25519Verify(signature, publicKey, resetMessage(request));
}

} // namespace licence
} // namespace rm
