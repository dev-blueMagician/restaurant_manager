#include "testsupport.h"

#include "licence/crypto.h"
#include "licence/machinecode.h"

namespace rm {
namespace test {

FakeClock::FakeClock()
    : m_now(QDate(2026, 11, 15), QTime(9, 0, 0), Qt::UTC)
{
}

namespace {

crypto::KeyPair testKeyPair()
{
    return crypto::ed25519KeyPair(crypto::blake2b(QByteArray("Restaurant Manager test vendor key"), 32));
}

} // namespace

QByteArray testSecretKey()
{
    return testKeyPair().secretKey;
}

QByteArray testPublicKey()
{
    return testKeyPair().publicKey;
}

QString testMachineCode()
{
    return MachineCode::fromIdentity(QStringLiteral("4c4c4544-0042-3510-8051-b4c04f4a3332"), 0x1234abcd);
}

QString otherMachineCode()
{
    return MachineCode::fromIdentity(QStringLiteral("4c4c4544-0042-3510-8051-b4c04f4a3332"), 0x1234abce);
}

void useFastPasswordHashing()
{
    crypto::setPasswordCost(64, 1);
}

} // namespace test
} // namespace rm
