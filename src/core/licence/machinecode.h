#ifndef RM_MACHINECODE_H
#define RM_MACHINECODE_H

#include <QCoreApplication>
#include <QString>

namespace rm {

// The machine code (FR-L1): 20 base 32 characters that identify this PC, shown as "7KD2M-Q9X4T-...". The
// first 19 come from a hash of the Windows machine ID and the system drive's volume serial number, and the
// last is a check character.
//
// The machine ID changes when Windows is reinstalled and the volume serial number changes when the system
// disk is replaced or reformatted. RAM, network cards, USB devices and Windows updates don't affect either.
class MachineCode
{
    Q_DECLARE_TR_FUNCTIONS(MachineCode)

public:
    static const int kLength = 20;

    // This PC's code. Throws Error if Windows doesn't report the machine ID or the drive serial number.
    static QString current();

    // The code for a given identity. current() uses this with this PC's values.
    static QString fromIdentity(const QString &machineGuid, quint32 volumeSerial);

    // Accepts a code as typed or pasted (any case, with or without dashes and spaces, with O, I or L in place
    // of 0 and 1) and checks the check character. Returns the 20-character code, or an empty string.
    static QString parse(const QString &text);

    // "7KD2M-Q9X4T-0B3XE-HN1VR"
    static QString format(const QString &code);
};

// The check character for a base 32 string, by the Luhn mod 32 algorithm. It catches every mistyped
// character and every swap of two neighbours except 0 with Z.
QChar luhn32CheckCharacter(const QString &body);
bool luhn32IsValid(const QString &codeWithCheck);

// Splits a code into groups joined by dashes.
QString groupCode(const QString &code, int groupSize = 5);

} // namespace rm

#endif
