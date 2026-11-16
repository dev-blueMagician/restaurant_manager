#ifndef RM_STARTUP_H
#define RM_STARTUP_H

#include <QByteArray>
#include <QString>

class QApplication;

namespace rm {

// Runs the start sequence (section 13, Key flows) and then the main window. Returns the exit code.
//
// 1. Take the single-copy lock (NFR-2).
// 2. Open the database and apply migrations.
// 3. Check the licence, or show the activation screen.
// 4. First run setup if there is no account yet, otherwise sign in.
// 5. The main window, with the idle lock.
int runApplication(QApplication &app);

// True if the key saved at keyPath is valid for this machine code. If a saved key exists but isn't valid,
// *problem explains why (FR-L4).
bool checkLicence(const QString &keyPath, const QString &machineCode, const QByteArray &publicKey, QString *problem);

// Sends Qt's messages to restaurant.log in the data folder. The old log is kept as restaurant.log.1 once the
// log passes 2 MB. removeLogFile() puts Qt's default message handler back and closes the file.
void installLogFile(const QString &path);
void removeLogFile();

} // namespace rm

#endif
