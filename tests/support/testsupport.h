#ifndef RM_TESTSUPPORT_H
#define RM_TESTSUPPORT_H

#include "clock.h"

#include <QByteArray>
#include <QDateTime>
#include <QString>

namespace rm {
namespace test {

// A clock the test moves by hand. It starts at 2026-11-15 09:00 UTC.
class FakeClock : public Clock
{
public:
    FakeClock();
    QDateTime nowUtc() const override { return m_now; }
    void advance(qint64 seconds) { m_now = m_now.addSecs(seconds); }
    void set(const QDateTime &now) { m_now = now; }

private:
    QDateTime m_now;
};

// The tests' own vendor key pair, made from a fixed seed. It is not the real vendor key, which is never in the
// repository.
QByteArray testSecretKey();
QByteArray testPublicKey();

// A machine code for a made-up PC.
QString testMachineCode();
QString otherMachineCode();

// Makes password hashing cheap, so tests run fast. Call it at the start of each test program.
void useFastPasswordHashing();

} // namespace test
} // namespace rm

#endif
