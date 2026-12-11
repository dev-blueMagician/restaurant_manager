#include "startup.h"
#include "texts.h"

#include "activationdialog.h"
#include "audit.h"
#include "backup.h"
#include "clock.h"
#include "currencies.h"
#include "datadir.h"
#include "error.h"
#include "firstrundialog.h"
#include "licence/licence.h"
#include "licence/machinecode.h"
#include "lockscreen.h"
#include "mainwindow.h"
#include "services.h"
#include "signindialog.h"
#include "inputhelper.h"
#include "theme.h"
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
    *problem = T("startup.saved_licence_key_doesn_t");
    return false;
}

int runApplication(QApplication &app)
{
    const QString dataDir = defaultDataDirectory();
    if (!QDir().mkpath(dataDir)) {
        ui::showError(nullptr, T("startup.data_folder_can_t_be")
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
            ui::showError(nullptr, T("startup.restaurant_manager_is_already_running"));
        else
            ui::showError(nullptr, T("startup.restaurant_manager_can_t_start")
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

    // FR-T1, FR-T2: the texts and fonts, built in, with any corrections beside the program.
    const QString programDir = QCoreApplication::applicationDirPath();
    for (const QString &problem :
         texts::load(texts::languageFromEnvironment(), QDir(programDir).filePath(QStringLiteral("texts"))))
        qWarning() << problem;
    for (const QString &problem : ui::loadTheme(programDir))
        qWarning() << problem;
    ui::applyTheme();

    // FR-X1 to FR-X3: searchable lists, Ctrl and +/- and the hotkeys, in every window from here on.
    ui::InputHelper inputHelper;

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
            if (!services->upgradeBackup().isEmpty())
                qInfo() << "Upgraded the data; the data as it was is in" << services->upgradeBackup();
            if (!restored.isEmpty())
                services->audit().record(audit::Restored, restored);
        } catch (const Error &e) {
            qCritical() << "Opening the database failed:" << e.what();
            ui::showError(nullptr, T("startup.your_data_can_t_be")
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

        // The three fixed currencies (2026-12-10), set up once on data from before them.
        try {
            services->currencies().ensureFixedCurrencies();
        } catch (const Error &e) {
            qWarning() << "The three currencies could not be set up:" << e.message();
        }

        MainWindow window(*services);
        IdleLock idleLock(*services, &window);
        idleLock.setTimeoutMinutes(services->settings().idleLockMinutes());
        QObject::connect(&window, &MainWindow::lockRequested, &idleLock, &IdleLock::lock);
        QObject::connect(&window, &MainWindow::idleMinutesChanged, &idleLock, &IdleLock::setTimeoutMinutes);
        QObject::connect(&window, &MainWindow::restartRequested, &app,
                         [&app]() { app.exit(MainWindow::kRestartExitCode); });
        QObject::connect(&window, &MainWindow::signOutRequested, &app,
                         [&app]() { app.exit(MainWindow::kSignOutExitCode); });
        window.show();
        const int result = app.exec();
        if (result == MainWindow::kSignOutExitCode) {
            services->account().signOut();
            qInfo() << "Signed out";
            continue;
        }
        if (result != MainWindow::kRestartExitCode) {
            qInfo() << "Stopping";
            return result;
        }
        qInfo() << "Starting again to restore a backup";
    }
}

} // namespace rm
