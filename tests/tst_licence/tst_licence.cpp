// Crypto wrappers, machine code, licence keys, reset codes, the vendor key file and the issue log
// (FR-L1 to FR-L6, FR-A5, NFR-5).

#include "error.h"
#include "licence/crypto.h"
#include "licence/issuelog.h"
#include "licence/licence.h"
#include "licence/machinecode.h"
#include "licence/vendorkeyfile.h"
#include "licence/vendorpublickey.h"
#include "testsupport.h"

#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QtTest>

#include <memory>

using namespace rm;
using namespace rm::test;

class TestLicence : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void randomBytes();
    void base32();
    void base32Strict();
    void normalise();
    void blake2bVector();
    void ed25519Vectors();
    void argon2idVector();

    void passwordHashing();
    void passwordHashTampering();
    void passwordCost();

    void machineCodeShape();
    void machineCodeCurrentPc();
    void machineCodeParse();
    void machineCodeCatchesTypos();

    void licenceKey();
    void licenceKeyRejects();
    void vendorPublicKeyPlaceholder();
    void keyFile();

    void resetRequest();
    void resetCode();

    void vendorKeyFile();
    void vendorKeyFileTampering();
    void issueLog();
};

void TestLicence::initTestCase()
{
    useFastPasswordHashing();
}

void TestLicence::randomBytes()
{
    const QByteArray a = crypto::randomBytes(32);
    const QByteArray b = crypto::randomBytes(32);
    QCOMPARE(a.size(), 32);
    QVERIFY(a != b);
    QVERIFY(a != QByteArray(32, '\0'));
    QCOMPARE(crypto::randomBytes(0).size(), 0);
}

void TestLicence::base32()
{
    QCOMPARE(crypto::base32Encode(QByteArray()), QString());
    QCOMPARE(crypto::base32Encode(QByteArray(1, '\0')), QStringLiteral("00"));
    QCOMPARE(crypto::base32Encode(QByteArray("f")), QStringLiteral("CR")); // 01100 110(00)
    QCOMPARE(crypto::base32Encode(QByteArray(5, '\xff')), QStringLiteral("ZZZZZZZZ"));

    for (int size = 1; size <= 70; ++size) {
        const QByteArray data = crypto::randomBytes(size);
        const QString text = crypto::base32Encode(data);
        QCOMPARE(text.size(), (size * 8 + 4) / 5);
        QByteArray back;
        QVERIFY(crypto::base32Decode(text, size, &back));
        QCOMPARE(back, data);
    }
}

void TestLicence::base32Strict()
{
    QByteArray out;
    QVERIFY(crypto::base32Decode(QStringLiteral("CR"), 1, &out));
    QCOMPARE(out, QByteArray("f"));
    QVERIFY(!crypto::base32Decode(QStringLiteral("CS"), 1, &out)); // unused bits not zero
    QVERIFY(!crypto::base32Decode(QStringLiteral("CRR"), 1, &out)); // wrong length
    QVERIFY(!crypto::base32Decode(QStringLiteral("CU"), 1, &out));  // U isn't in the alphabet
}

void TestLicence::normalise()
{
    QCOMPARE(crypto::normaliseCode(QStringLiteral(" abc-def \n ghj ")), QStringLiteral("ABCDEFGHJ"));
    QCOMPARE(crypto::normaliseCode(QStringLiteral("oOiIlL")), QStringLiteral("001111"));
    QCOMPARE(crypto::normaliseCode(QStringLiteral("ABU")), QString());
    QCOMPARE(crypto::normaliseCode(QStringLiteral("AB*")), QString());
}

void TestLicence::blake2bVector()
{
    // BLAKE2b-512 of the empty string (RFC 7693).
    QCOMPARE(crypto::blake2b(QByteArray(), 64).toHex(),
             QByteArray("786a02f742015903c6c6fd852552d272912f4740e15847618a86e217f71f5419"
                        "d25e1031afee585313896444934eb04b903a685b1448b755d56f701afe9be2ce"));
}

void TestLicence::ed25519Vectors()
{
    // RFC 8032, section 7.1, tests 1 and 2.
    {
        const crypto::KeyPair pair = crypto::ed25519KeyPair(
            QByteArray::fromHex("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60"));
        QCOMPARE(pair.publicKey.toHex(), QByteArray("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"));
        const QByteArray signature = crypto::ed25519Sign(pair.secretKey, QByteArray());
        QCOMPARE(signature.toHex(), QByteArray("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
                                               "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"));
        QVERIFY(crypto::ed25519Verify(signature, pair.publicKey, QByteArray()));
        QVERIFY(!crypto::ed25519Verify(signature, pair.publicKey, QByteArray("x")));
    }
    {
        const crypto::KeyPair pair = crypto::ed25519KeyPair(
            QByteArray::fromHex("4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb"));
        QCOMPARE(pair.publicKey.toHex(), QByteArray("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c"));
        const QByteArray message = QByteArray::fromHex("72");
        const QByteArray signature = crypto::ed25519Sign(pair.secretKey, message);
        QCOMPARE(signature.toHex(), QByteArray("92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
                                               "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"));
        QVERIFY(crypto::ed25519Verify(signature, pair.publicKey, message));
    }
    // Wrong sizes are refused rather than read past.
    QVERIFY(!crypto::ed25519Verify(QByteArray(63, 'a'), testPublicKey(), QByteArray()));
    QVERIFY(!crypto::ed25519Verify(QByteArray(64, 'a'), QByteArray(31, 'a'), QByteArray()));
}

void TestLicence::argon2idVector()
{
    // RFC 9106, section 5.3: Argon2id, 32 KiB, 3 passes, 4 lanes, with a secret and associated data.
    const QByteArray hash = crypto::argon2id(QByteArray(32, '\x01'), QByteArray(16, '\x02'), 32, 3, 32,
                                             QByteArray(8, '\x03'), QByteArray(12, '\x04'), 4);
    QCOMPARE(hash.toHex(), QByteArray("0d640df58d78766c08c037a34a8b53c9d01ef0452d75b65eb52520e96b01e659"));
}

void TestLicence::passwordHashing()
{
    const QString hash = crypto::hashPassword(QStringLiteral("correct horse"));
    QVERIFY(hash.startsWith(QStringLiteral("$argon2id$v=19$m=64,t=1,p=1$")));
    QVERIFY(crypto::verifyPassword(QStringLiteral("correct horse"), hash));
    QVERIFY(!crypto::verifyPassword(QStringLiteral("correct horsE"), hash));
    QVERIFY(!crypto::verifyPassword(QString(), hash));
    QVERIFY(hash != crypto::hashPassword(QStringLiteral("correct horse"))); // random salt

    // The same text typed in composed or decomposed form is the same password.
    const QString composed = QString::fromUtf8("caf\xC3\xA9 12345");   // e with acute as one character
    const QString decomposed = QString::fromUtf8("cafe\xCC\x81 12345"); // e followed by a combining accent
    QVERIFY(composed != decomposed);
    QVERIFY(crypto::verifyPassword(decomposed, crypto::hashPassword(composed)));
}

void TestLicence::passwordHashTampering()
{
    const QString hash = crypto::hashPassword(QStringLiteral("correct horse"));
    QStringList parts = hash.split(QLatin1Char('$'));

    QVERIFY(!crypto::verifyPassword(QStringLiteral("correct horse"), QString()));
    QVERIFY(!crypto::verifyPassword(QStringLiteral("correct horse"), QStringLiteral("$argon2i$v=19$m=64,t=1,p=1$aaaaaaaaaaa$aaaaaaaaaaaaaaaaaaaaaa")));

    QStringList changedHash = parts;
    QString last = changedHash.last();
    last[0] = last.at(0) == QLatin1Char('A') ? QLatin1Char('B') : QLatin1Char('A');
    changedHash.last() = last;
    QVERIFY(!crypto::verifyPassword(QStringLiteral("correct horse"), changedHash.join(QLatin1Char('$'))));

    QStringList changedCost = parts;
    changedCost[3] = QStringLiteral("m=128,t=1,p=1");
    QVERIFY(!crypto::verifyPassword(QStringLiteral("correct horse"), changedCost.join(QLatin1Char('$'))));

    QStringList absurdCost = parts;
    absurdCost[3] = QStringLiteral("m=4000000000,t=1,p=1");
    QVERIFY(!crypto::verifyPassword(QStringLiteral("correct horse"), absurdCost.join(QLatin1Char('$'))));
}

void TestLicence::passwordCost()
{
    // The real cost: 64 MiB and 3 passes. Shows how long signing in takes on this PC.
    crypto::setPasswordCost(65536, 3);
    QElapsedTimer timer;
    timer.start();
    const QString hash = crypto::hashPassword(QStringLiteral("correct horse"));
    const qint64 hashMs = timer.restart();
    QVERIFY(crypto::verifyPassword(QStringLiteral("correct horse"), hash));
    const qint64 verifyMs = timer.elapsed();
    useFastPasswordHashing();
    qInfo("Argon2id at 64 MiB, 3 passes: hash %lld ms, verify %lld ms", hashMs, verifyMs);
    QVERIFY(hash.contains(QStringLiteral("m=65536,t=3,p=1")));
    QVERIFY2(verifyMs < 3000, "Signing in should take well under 3 seconds");
}

void TestLicence::machineCodeShape()
{
    const QString code = testMachineCode();
    QCOMPARE(code.size(), MachineCode::kLength);
    QCOMPARE(crypto::normaliseCode(code), code);
    QVERIFY(luhn32IsValid(code));
    QCOMPARE(code, testMachineCode()); // the same PC always gives the same code
    QVERIFY(code != otherMachineCode());
    // Case and surrounding spaces of the machine ID don't matter.
    QCOMPARE(MachineCode::fromIdentity(QStringLiteral(" 4C4C4544-0042-3510-8051-B4C04F4A3332 "), 0x1234abcd), code);

    const QString formatted = MachineCode::format(code);
    QCOMPARE(formatted.size(), 23);
    QCOMPARE(formatted.count(QLatin1Char('-')), 3);
}

void TestLicence::machineCodeCurrentPc()
{
    const QString code = MachineCode::current();
    QCOMPARE(code.size(), MachineCode::kLength);
    QVERIFY(luhn32IsValid(code));
    QCOMPARE(MachineCode::current(), code);
    qInfo("This PC's machine code: %s", qPrintable(MachineCode::format(code)));
}

void TestLicence::machineCodeParse()
{
    const QString code = testMachineCode();
    QCOMPARE(MachineCode::parse(code), code);
    QCOMPARE(MachineCode::parse(MachineCode::format(code)), code);
    QCOMPARE(MachineCode::parse(QStringLiteral("  ") + MachineCode::format(code).toLower() + QStringLiteral("\n")), code);
    QString confusable = code;
    confusable.replace(QLatin1Char('0'), QLatin1Char('O')).replace(QLatin1Char('1'), QLatin1Char('l'));
    QCOMPARE(MachineCode::parse(confusable), code);

    QCOMPARE(MachineCode::parse(code.left(19)), QString());
    QCOMPARE(MachineCode::parse(code + QLatin1Char('0')), QString());
    QCOMPARE(MachineCode::parse(QString()), QString());
}

void TestLicence::machineCodeCatchesTypos()
{
    const QString code = testMachineCode();
    // Every single wrong character is caught.
    for (int i = 0; i < code.size(); ++i) {
        for (int v = 0; v < 32; ++v) {
            QString typo = code;
            typo[i] = crypto::base32Char(v);
            if (typo != code)
                QVERIFY2(!luhn32IsValid(typo), qPrintable(typo));
        }
    }
    // Every swap of two neighbours is caught, except 0 with Z, the one blind spot of Luhn mod 32.
    for (int seed = 0; seed < 200; ++seed) {
        const QString other = MachineCode::fromIdentity(QStringLiteral("guid-%1").arg(seed), quint32(seed));
        for (int i = 0; i + 1 < other.size(); ++i) {
            QString swapped = other;
            swapped[i] = other.at(i + 1);
            swapped[i + 1] = other.at(i);
            if (swapped == other)
                continue;
            const QString pair = QString(other.at(i)) + other.at(i + 1);
            if (pair == QLatin1String("0Z") || pair == QLatin1String("Z0"))
                continue;
            QVERIFY2(!luhn32IsValid(swapped), qPrintable(swapped));
        }
    }
}

void TestLicence::licenceKey()
{
    const QString machine = testMachineCode();
    const QString key = licence::issueLicenceKey(machine, testSecretKey());
    QCOMPARE(key.size(), licence::kSignatureLength);
    QVERIFY(licence::verifyLicenceKey(key, machine, testPublicKey()));

    // Pasted with line breaks, spaces, dashes or in lower case, it still works.
    QString messy = key.toLower();
    messy.insert(50, QStringLiteral("\r\n  "));
    messy.insert(20, QLatin1Char('-'));
    QVERIFY(licence::verifyLicenceKey(messy, machine, testPublicKey()));
    QCOMPARE(licence::normaliseSignature(messy), key);

    // The same machine always gets the same key.
    QCOMPARE(licence::issueLicenceKey(machine, testSecretKey()), key);
}

void TestLicence::licenceKeyRejects()
{
    const QString machine = testMachineCode();
    const QString key = licence::issueLicenceKey(machine, testSecretKey());

    QVERIFY(!licence::verifyLicenceKey(key, otherMachineCode(), testPublicKey()));
    QVERIFY(!licence::verifyLicenceKey(key, machine, QByteArray()));
    QVERIFY(!licence::verifyLicenceKey(key, machine, QByteArray(32, '\0')));
    QVERIFY(!licence::verifyLicenceKey(key.left(102), machine, testPublicKey()));
    QVERIFY(!licence::verifyLicenceKey(QString(), machine, testPublicKey()));

    // Any changed character breaks the key.
    for (int i = 0; i < key.size(); i += 7) {
        QString changed = key;
        changed[i] = changed.at(i) == QLatin1Char('A') ? QLatin1Char('B') : QLatin1Char('A');
        QVERIFY(!licence::verifyLicenceKey(changed, machine, testPublicKey()));
    }

    // A key made with another vendor key pair doesn't work.
    const crypto::KeyPair other = crypto::ed25519KeyPair(QByteArray(32, '\x07'));
    QVERIFY(!licence::verifyLicenceKey(licence::issueLicenceKey(machine, other.secretKey), machine, testPublicKey()));

    // The key generator refuses a mistyped machine code.
    QString typo = machine;
    typo[3] = typo.at(3) == QLatin1Char('A') ? QLatin1Char('B') : QLatin1Char('A');
    QVERIFY_EXCEPTION_THROWN(licence::issueLicenceKey(typo, testSecretKey()), Error);
}

void TestLicence::vendorPublicKeyPlaceholder()
{
    const QByteArray configured = QByteArray(RM_VENDOR_PUBLIC_KEY);
    const bool placeholder = configured == QByteArray(64, '0');
    // A build with the placeholder accepts no key; a build with the real key has 32 bytes of it.
    QCOMPARE(licence::vendorPublicKey().isEmpty(), placeholder);
    if (!placeholder)
        QCOMPARE(licence::vendorPublicKey().size(), 32);
}

void TestLicence::keyFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("licence.key"));
    QCOMPARE(licence::readKeyFile(path), QString());
    const QString key = licence::issueLicenceKey(testMachineCode(), testSecretKey());
    licence::writeKeyFile(path, key);
    QCOMPARE(licence::readKeyFile(path), key);
    licence::writeKeyFile(path, key.toLower());
    QCOMPARE(licence::readKeyFile(path), key.toLower());
}

void TestLicence::resetRequest()
{
    const QString machine = testMachineCode();
    const QString nonce = licence::newResetNonce();
    QCOMPARE(nonce.size(), licence::kResetNonceLength);
    QVERIFY(nonce != licence::newResetNonce());

    const QString request = licence::makeResetRequest(machine, nonce);
    QCOMPARE(request.size(), licence::kResetRequestLength);
    QVERIFY(request.startsWith(machine.left(19)));

    QString parsed, parsedMachine;
    QVERIFY(licence::parseResetRequest(groupCode(request).toLower(), &parsed, &parsedMachine));
    QCOMPARE(parsed, request);
    QCOMPARE(parsedMachine, machine);

    QString typo = request;
    typo[25] = typo.at(25) == QLatin1Char('A') ? QLatin1Char('B') : QLatin1Char('A');
    QVERIFY(!licence::parseResetRequest(typo, &parsed, &parsedMachine));
    QVERIFY(!licence::parseResetRequest(machine, &parsed, &parsedMachine)); // a machine code isn't a request
}

void TestLicence::resetCode()
{
    const QString machine = testMachineCode();
    const QString request = licence::makeResetRequest(machine, licence::newResetNonce());
    const QString code = licence::issueResetCode(request, testSecretKey());
    QCOMPARE(code.size(), licence::kSignatureLength);
    QVERIFY(licence::verifyResetCode(code, request, testPublicKey()));

    // Only for this request: not another one from the same PC, and not one from another PC.
    QVERIFY(!licence::verifyResetCode(code, licence::makeResetRequest(machine, licence::newResetNonce()), testPublicKey()));
    QVERIFY(!licence::verifyResetCode(code, licence::makeResetRequest(otherMachineCode(), request.mid(19, 10)),
                                      testPublicKey()));

    // Keys and codes sign different messages, so neither works as the other.
    const QString key = licence::issueLicenceKey(machine, testSecretKey());
    QVERIFY(!licence::verifyLicenceKey(code, machine, testPublicKey()));
    QVERIFY(!licence::verifyResetCode(key, request, testPublicKey()));
}

void TestLicence::vendorKeyFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("keys/vendor_private.key"));
    const QString passphrase = QStringLiteral("a long vendor passphrase");

    QVERIFY_EXCEPTION_THROWN(licence::VendorKeyFile::create(path, QStringLiteral("short"), 64, 1), Error);
    QVERIFY(!QFile::exists(path));

    const QByteArray publicKey = licence::VendorKeyFile::create(path, passphrase, 64, 1);
    QCOMPARE(publicKey.size(), 32);
    QCOMPARE(QFileInfo(path).size(), qint64(136));

    std::unique_ptr<licence::VendorKey> key(licence::VendorKeyFile::open(path, passphrase));
    QCOMPARE(key->publicKey(), publicKey);
    QCOMPARE(key->secretKey().size(), 64);

    // What the key file signs, the matching public key accepts.
    const QString licenceKey = licence::issueLicenceKey(testMachineCode(), key->secretKey());
    QVERIFY(licence::verifyLicenceKey(licenceKey, testMachineCode(), publicKey));

    QVERIFY_EXCEPTION_THROWN(licence::VendorKeyFile::open(path, QStringLiteral("the wrong passphrase")), Error);
    // An existing key file is never overwritten.
    QVERIFY_EXCEPTION_THROWN(licence::VendorKeyFile::create(path, passphrase, 64, 1), Error);
    std::unique_ptr<licence::VendorKey> again(licence::VendorKeyFile::open(path, passphrase));
    QCOMPARE(again->publicKey(), publicKey);

    QCOMPARE(licence::publicKeyLine(publicKey),
             QStringLiteral("#define RM_VENDOR_PUBLIC_KEY \"%1\"").arg(QString::fromLatin1(publicKey.toHex())));
}

void TestLicence::vendorKeyFileTampering()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("vendor_private.key"));
    const QString passphrase = QStringLiteral("a long vendor passphrase");
    licence::VendorKeyFile::create(path, passphrase, 64, 1);

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray original = file.readAll();
    file.close();

    // Changing any byte after the cost fields makes the file fail to open. (Changing the cost fields changes the
    // derived key, which fails the same way, but may ask for a lot of memory first.)
    for (int i = 16; i < original.size(); ++i) {
        QByteArray changed = original;
        changed[i] = char(changed.at(i) ^ 0x01);
        const QString changedPath = dir.filePath(QStringLiteral("changed.key"));
        QFile::remove(changedPath);
        QFile out(changedPath);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(changed);
        out.close();
        QVERIFY_EXCEPTION_THROWN(licence::VendorKeyFile::open(changedPath, passphrase), Error);
    }

    const QString shortPath = dir.filePath(QStringLiteral("short.key"));
    QFile shortFile(shortPath);
    QVERIFY(shortFile.open(QIODevice::WriteOnly));
    shortFile.write(original.left(100));
    shortFile.close();
    QVERIFY_EXCEPTION_THROWN(licence::VendorKeyFile::open(shortPath, passphrase), Error);
}

void TestLicence::issueLog()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QString::fromLatin1(licence::kIssueLogFileName));
    const QDateTime when(QDate(2026, 11, 15), QTime(10, 30, 0));
    licence::appendIssueLog(path, when, QStringLiteral("licence"), QStringLiteral("7KD2M-Q9X4T-0B3XE-HN1VR"),
                            QStringLiteral("Golden Dragon, Taipei"));
    licence::appendIssueLog(path, when, QStringLiteral("reset"), QStringLiteral("7KD2M-Q9X4T-0B3XE-HN1VR"),
                            QStringLiteral("=HYPERLINK(\"x\")"));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray data = file.readAll();
    QVERIFY(data.startsWith("\xEF\xBB\xBF"));
    const QList<QByteArray> lines = data.mid(3).split('\n');
    QCOMPARE(lines.size(), 4); // header, two entries, and the empty text after the last line break
    QCOMPARE(lines.at(0), QByteArray("issued_at,kind,machine_code,note\r"));
    QCOMPARE(lines.at(1), QByteArray("2026-11-15T10:30:00,licence,7KD2M-Q9X4T-0B3XE-HN1VR,\"Golden Dragon, Taipei\"\r"));
    // A note that a spreadsheet would run as a formula is made harmless.
    QCOMPARE(lines.at(2), QByteArray("2026-11-15T10:30:00,reset,7KD2M-Q9X4T-0B3XE-HN1VR,\"'=HYPERLINK(\"\"x\"\")\"\r"));
}

QTEST_GUILESS_MAIN(TestLicence)
#include "tst_licence.moc"
