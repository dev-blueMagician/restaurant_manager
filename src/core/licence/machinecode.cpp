#include "licence/machinecode.h"

#include "error.h"
#include "licence/crypto.h"

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace rm {

namespace {

const int kBase = 32;

int luhnSum(const QString &code, int firstFactor)
{
    int factor = firstFactor;
    int sum = 0;
    for (int i = code.size() - 1; i >= 0; --i) {
        int addend = factor * crypto::base32Value(code.at(i));
        factor = factor == 2 ? 1 : 2;
        addend = addend / kBase + addend % kBase;
        sum += addend;
    }
    return sum;
}

#ifdef Q_OS_WIN
QString readMachineGuid()
{
    HKEY key = 0;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", 0, KEY_READ | KEY_WOW64_64KEY,
                      &key)
        != ERROR_SUCCESS)
        return QString();
    wchar_t buffer[256];
    DWORD size = sizeof(buffer);
    DWORD type = 0;
    const LONG result = RegQueryValueExW(key, L"MachineGuid", NULL, &type, reinterpret_cast<LPBYTE>(buffer), &size);
    RegCloseKey(key);
    if (result != ERROR_SUCCESS || type != REG_SZ)
        return QString();
    QString guid = QString::fromWCharArray(buffer, int(size / sizeof(wchar_t)));
    while (guid.endsWith(QChar(0)))
        guid.chop(1);
    return guid;
}

bool readSystemVolumeSerial(quint32 *serial)
{
    wchar_t windowsDir[MAX_PATH + 1];
    const UINT length = GetSystemWindowsDirectoryW(windowsDir, MAX_PATH);
    if (length == 0 || length > MAX_PATH)
        return false;
    wchar_t volume[MAX_PATH + 1];
    if (!GetVolumePathNameW(windowsDir, volume, MAX_PATH))
        return false;
    DWORD value = 0;
    if (!GetVolumeInformationW(volume, NULL, 0, &value, NULL, NULL, NULL, 0))
        return false;
    *serial = quint32(value);
    return true;
}
#endif

} // namespace

const int MachineCode::kLength;

QString MachineCode::current()
{
#ifdef Q_OS_WIN
    const QString guid = readMachineGuid();
    quint32 serial = 0;
    if (guid.isEmpty() || !readSystemVolumeSerial(&serial))
        throw Error(tr("Windows didn't report this PC's machine ID, so the machine code can't be worked out."));
    return fromIdentity(guid, serial);
#else
    throw Error(tr("The machine code can only be worked out on Windows."));
#endif
}

QString MachineCode::fromIdentity(const QString &machineGuid, quint32 volumeSerial)
{
    QByteArray data("RestaurantManager machine code v1");
    data.append('\0');
    data.append(machineGuid.trimmed().toLower().toUtf8());
    data.append('\0');
    for (int shift = 0; shift < 32; shift += 8)
        data.append(char((volumeSerial >> shift) & 0xFF));

    // 12 bytes encode to 20 characters; the first 19 hold 95 bits of the hash.
    const QString body = crypto::base32Encode(crypto::blake2b(data, 32).left(12)).left(kLength - 1);
    return body + luhn32CheckCharacter(body);
}

QString MachineCode::parse(const QString &text)
{
    const QString code = crypto::normaliseCode(text);
    if (code.size() != kLength || !luhn32IsValid(code))
        return QString();
    return code;
}

QString MachineCode::format(const QString &code)
{
    return groupCode(code, 5);
}

QChar luhn32CheckCharacter(const QString &body)
{
    const int remainder = luhnSum(body, 2) % kBase;
    return crypto::base32Char((kBase - remainder) % kBase);
}

bool luhn32IsValid(const QString &codeWithCheck)
{
    if (codeWithCheck.size() < 2)
        return false;
    for (int i = 0; i < codeWithCheck.size(); ++i) {
        if (crypto::base32Value(codeWithCheck.at(i)) < 0)
            return false;
    }
    return luhnSum(codeWithCheck, 1) % kBase == 0;
}

QString groupCode(const QString &code, int groupSize)
{
    QString out;
    for (int i = 0; i < code.size(); i += groupSize) {
        if (i > 0)
            out += QLatin1Char('-');
        out += code.mid(i, groupSize);
    }
    return out;
}

} // namespace rm
