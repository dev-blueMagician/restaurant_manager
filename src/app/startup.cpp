#include "startup.h"

#include "activationdialog.h"
#include "audit.h"
#include "backup.h"
#include "clock.h"
#include "datadir.h"
#include "error.h"
#include "firstrundialog.h"
#include "licence/licence.h"
#include "licence/machinecode.h"
#include "lockscreen.h"
#include "mainwindow.h"
#include "services.h"
#include "signindialog.h"
#include "uihelpers.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QMutex>
#include <QScopedPointer>
#include <QtDebug>

namespace rm {

namespace {

QFile *g_logFile = nullptr;
QMutex g_logMutex;

void writeLogMessage(QtMsgType type, const QMessageLogContext &, const QString &message)
{
    const char *level = "debug";
    switch (type) {
    case QtDebugMsg:
        level = "debug";
        break;
    case QtInfoMsg:
        level = "info";
        break;
    case QtWarningMsg:
        level = "warning";
        break;
    case QtCriticalMsg:
        level = "critical";
        break;
    case QtFatalMsg:
        level = "fatal";
        break;
    }
    QMutexLocker locker(&g_logMutex);
    if (!g_logFile)
        return;
    const QByteArray line = toIsoUtc(QDateTime::currentDateTimeUtc()).toUtf8() + ' ' + level + ' '
        + message.toUtf8() + "\r\n";
    g_logFile->write(line);
    g_logFile->flush();
}

} // namespace

void installLogFile(const QString &path)
{
    QFileInfo info(path);
    if (info.exists() && info.size() > 2 * 1024 * 1024) {
        QFile::remove(path + QStringLiteral(".1"));
        QFile::rename(path, path + QStringLiteral(".1"));
    }
    QFile *file = new QFile(path);
    if (!file->open(QIODevice::WriteOnly | QIODevice::Append)) {
        delete file;
        return;
    }
    {
        QMutexLocker locker(&g_logMutex);
        g_logFile = file;
    }
    qInstallMessageHandler(writeLogMessage);
}

void removeLogFile()
{
    qInstallMessageHandler(nullptr);
    QMutexLocker locker(&g_logMutex);
    delete g_logFile;
    g_logFile = nullptr;
}

bool checkLicence(const QString &keyPath, const QString &machineCode, const QByteArray &publicKey, QString *problem)
{
    QString key;
    try {
        key = licence::readKeyFile(keyPath);
    } catch (const Error &e) {
        *problem = e.message();
        return false;
    }
    if (key.isEmpty())
        return false;
    if (licence::verifyLicenceKey(key, machineCode, publicKey))
        return true;
    *problem = QCoreApplication::translate(
        "Startup", "The saved licence key doesn't match this PC. This happens after Windows is reinstalled or the "
                   "system disk is replaced or reformatted. Your data is not affected. Send the new machine code "
                   "below to your vendor for a new key.");
    return false;
}

int runApplication(QApplication &app)
{
    const QString dataDir = defaultDataDirectory();
    if (!QDir().mkpath(dataDir)) {
        ui::showError(nullptr, QCoreApplication::translate("Startup", "The data folder %1 can't be created.")
                                   .arg(QDir::toNativeSeparators(dataDir)));
        return 1;
    }
    // NFR-2: one copy at a time. A stale lock left by a crash is taken over, because QLockFile checks whether
    // the process that made it is still running. The lock comes before the log, so a copy that is turned away
    // doesn't write into the running copy's log.
    QLockFile lock(QDir(dataDir).filePath(QStringLiteral("restaurant.lock")));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0)) {
        if (lock.error() == QLockFile::LockFailedError)
            ui::showError(nullptr, QCoreApplication::translate(
                                       "Startup", "Restaurant Manager is already running on this PC. Switch to the "
                                                  "open window, or close it before starting it again."));
        else
            ui::showError(nullptr, QCoreApplication::translate("Startup", "Restaurant Manager can't start, because "
                                                                          "it can't write to its data folder %1.")
                                       .arg(QDir::toNativeSeparators(dataDir)));
        return 1;
    }

    // Removed again before this function returns, so nothing is logged through it while the program exits.
    struct LogFile
    {
        explicit LogFile(const QString &path) { installLogFile(path); }
        ~LogFile() { removeLogFile(); }
    } logFile(QDir(dataDir).filePath(QStringLiteral("restaurant.log")));
    qInfo() << "Starting" << QCoreApplication::applicationVersion() << "with data in" << dataDir;

    SystemClock clock;
    // Normally once; again after a restore was staged, which is put in place before the database is opened.
    for (;;) {
        QString restored;
        try {
            restored = BackupService::applyStagedRestore(dataDir, clock.nowUtc());
        } catch (const Error &e) {
            qCritical() << "Restore failed:" << e.what();
            ui::showError(nullptr, e.message());
        }
        if (!restored.isEmpty())
            qInfo() << restored;

        QScopedPointer<Services> services;
        try {
            services.reset(new Services(dataDir, clock));
            if (!restored.isEmpty())
                services->audit().record(audit::Restored, restored);
        } catch (const Error &e) {
            qCritical() << "Opening the database failed:" << e.what();
            ui::showError(nullptr, QCoreApplication::translate("Startup", "Your data can't be opened.\n\n%1")
                                       .arg(e.message()));
            return 1;
        }

        // Section 10: a dated backup on the first start each day. A failure is logged, not shown: it mustn't stop
        // the restaurant working.
        try {
            const QString made = services->backup().makeDailyBackup();
            if (!made.isEmpty())
                qInfo() << "Daily backup" << made;
        } catch (const Error &e) {
            qWarning() << "The daily backup failed:" << e.what();
        }

        QString machineCode;
        try {
            machineCode = MachineCode::current();
        } catch (const Error &e) {
            ui::showError(nullptr, e.message());
            return 1;
        }

        const QByteArray publicKey = licence::vendorPublicKey();
        QString problem;
        if (!checkLicence(services->licenceKeyPath(), machineCode, publicKey, &problem)) {
            if (!problem.isEmpty())
                qWarning() << "Licence check failed:" << problem;
            ActivationDialog activation(*services, machineCode, publicKey, problem);
            if (activation.exec() != QDialog::Accepted)
                return 0;
        }

        if (!services->account().hasAccount()) {
            FirstRunDialog firstRun(*services);
            if (firstRun.exec() != QDialog::Accepted)
                return 0;
        } else {
            SignInDialog signIn(*services, machineCode, publicKey);
            if (signIn.exec() != QDialog::Accepted)
                return 0;
        }

        MainWindow window(*services);
        IdleLock idleLock(*services, &window);
        idleLock.setTimeoutMinutes(services->settings().idleLockMinutes());
        QObject::connect(&window, &MainWindow::lockRequested, &idleLock, &IdleLock::lock);
        QObject::connect(&window, &MainWindow::idleMinutesChanged, &idleLock, &IdleLock::setTimeoutMinutes);
        QObject::connect(&window, &MainWindow::restartRequested, &app,
                         [&app]() { app.exit(MainWindow::kRestartExitCode); });
        window.show();
        const int result = app.exec();
        if (result != MainWindow::kRestartExitCode) {
            qInfo() << "Stopping";
            return result;
        }
        qInfo() << "Starting again to restore a backup";
    }
}

} // namespace rm
