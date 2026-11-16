#include "backuptab.h"

#include "account.h"
#include "audit.h"
#include "backup.h"
#include "clock.h"
#include "decimal.h"
#include "demodata.h"
#include "error.h"
#include "services.h"
#include "uihelpers.h"

#include <QComboBox>
#include <QDateEdit>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardItemModel>
#include <QTableView>
#include <QUrl>
#include <QVBoxLayout>

namespace rm {

namespace {

QString sizeText(qint64 bytes)
{
    if (bytes < 1024 * 1024)
        return BackupService::tr("%1 KB").arg((bytes + 1023) / 1024);
    return BackupService::tr("%1 MB").arg(formatScaled(mulDiv(bytes, 10, 1024 * 1024), 1, 1));
}

QString localTime(const QDateTime &time)
{
    return time.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

} // namespace

// --- BackupTab ---

BackupTab::BackupTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("backupTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);

    QGroupBox *automatic = new QGroupBox(tr("Backups"));
    QVBoxLayout *automaticLayout = new QVBoxLayout(automatic);
    m_folder = ui::plainLabel();
    m_folder->setObjectName(QStringLiteral("backupFolder"));
    m_folder->setWordWrap(true);
    automaticLayout->addWidget(m_folder);
    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("backupsTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("Backup") << tr("Made") << tr("Size"));
    m_table->setModel(m_model);
    automaticLayout->addWidget(m_table, 1);
    QHBoxLayout *backupButtons = new QHBoxLayout;
    QPushButton *now = new QPushButton(tr("&Back up now to a folder..."));
    now->setObjectName(QStringLiteral("backUpNow"));
    now->setToolTip(tr("For example to a USB stick, to keep a copy away from this PC"));
    QPushButton *open = new QPushButton(tr("&Open the backup folder"));
    open->setObjectName(QStringLiteral("openFolder"));
    backupButtons->addWidget(now);
    backupButtons->addWidget(open);
    backupButtons->addStretch(1);
    automaticLayout->addLayout(backupButtons);
    m_backupMessage = ui::messageLabel();
    automaticLayout->addWidget(m_backupMessage);
    layout->addWidget(automatic, 1);

    QGroupBox *restoreBox = new QGroupBox(tr("Restore"));
    QFormLayout *restoreForm = new QFormLayout(restoreBox);
    QLabel *help = ui::plainLabel(tr("Restoring replaces all the data on this PC with the backup. The data as it is now "
                                     "is kept in the backup folder first. Restaurant Manager then starts again; sign in "
                                     "with the username and password that were in use when the backup was made."));
    help->setWordWrap(true);
    restoreForm->addRow(help);
    m_file = new QLineEdit;
    m_file->setObjectName(QStringLiteral("restoreFile"));
    QPushButton *browseButton = new QPushButton(tr("Bro&wse..."));
    browseButton->setObjectName(QStringLiteral("browse"));
    QPushButton *checkButton = new QPushButton(tr("&Check"));
    checkButton->setObjectName(QStringLiteral("check"));
    QHBoxLayout *fileRow = new QHBoxLayout;
    fileRow->addWidget(m_file, 1);
    fileRow->addWidget(browseButton);
    fileRow->addWidget(checkButton);
    restoreForm->addRow(tr("Backup &file:"), fileRow);
    m_check = ui::plainLabel();
    m_check->setObjectName(QStringLiteral("checkResult"));
    m_check->setWordWrap(true);
    restoreForm->addRow(m_check);
    m_password = ui::passwordEdit();
    m_password->setObjectName(QStringLiteral("restorePassword"));
    m_restore = new QPushButton(tr("&Restore..."));
    m_restore->setObjectName(QStringLiteral("restore"));
    m_restore->setEnabled(false);
    QHBoxLayout *passwordRow = new QHBoxLayout;
    passwordRow->addWidget(m_password, 1);
    passwordRow->addWidget(m_restore);
    restoreForm->addRow(tr("Your &password:"), passwordRow);
    m_restoreMessage = ui::messageLabel();
    restoreForm->addRow(m_restoreMessage);
    layout->addWidget(restoreBox);

    QGroupBox *demo = new QGroupBox(tr("Demo data"));
    QVBoxLayout *demoLayout = new QVBoxLayout(demo);
    QLabel *demoHelp = ui::plainLabel(tr("To try Restaurant Manager, fill a new, empty database with two months of example "
                                         "suppliers, menu, deliveries, sales and payments. Use a separate data folder for "
                                         "this, not your restaurant's real data."));
    demoHelp->setWordWrap(true);
    demoLayout->addWidget(demoHelp);
    m_demo = new QPushButton(tr("&Load demo data"));
    m_demo->setObjectName(QStringLiteral("loadDemo"));
    QHBoxLayout *demoRow = new QHBoxLayout;
    demoRow->addWidget(m_demo);
    demoRow->addStretch(1);
    demoLayout->addLayout(demoRow);
    m_demoMessage = ui::messageLabel();
    demoLayout->addWidget(m_demoMessage);
    layout->addWidget(demo);

    connect(now, &QPushButton::clicked, this, &BackupTab::chooseFolder);
    connect(open, &QPushButton::clicked, this, &BackupTab::openFolder);
    connect(browseButton, &QPushButton::clicked, this, &BackupTab::browse);
    connect(checkButton, &QPushButton::clicked, this, &BackupTab::checkChosen);
    connect(m_file, &QLineEdit::returnPressed, this, &BackupTab::checkChosen);
    connect(m_file, &QLineEdit::textChanged, this, [this]() {
        // A new file must be checked before it can be restored.
        m_restore->setEnabled(false);
        m_checkedFile.clear();
    });
    connect(m_restore, &QPushButton::clicked, this, &BackupTab::restoreClicked);
    connect(m_password, &QLineEdit::returnPressed, this, &BackupTab::restoreClicked);
    connect(m_demo, &QPushButton::clicked, this, &BackupTab::loadDemo);
    refresh();
}

void BackupTab::refresh()
{
    m_model->removeRows(0, m_model->rowCount());
    try {
        m_folder->setText(tr("A backup is made automatically in %1 on the first start each day, and the last %2 are "
                             "kept.")
                              .arg(QDir::toNativeSeparators(m_services.backup().backupDirectory()))
                              .arg(BackupService::kKeepDaily));
        for (const BackupFile &f : m_services.backup().dailyBackups()) {
            m_model->appendRow(QList<QStandardItem *>() << ui::cell(f.fileName) << ui::cell(localTime(f.modified))
                                                        << ui::cell(sizeText(f.size), true));
        }
        m_demo->setEnabled(DemoData::canLoad(m_services));
    } catch (const Error &e) {
        ui::setMessage(m_backupMessage, e.message());
    }
    m_table->resizeColumnsToContents();
}

bool BackupTab::backUpTo(const QString &folder)
{
    try {
        ui::BusyCursor busy;
        const QString path = m_services.backup().backupTo(folder);
        ui::setMessage(m_backupMessage, tr("Backed up to %1.").arg(QDir::toNativeSeparators(path)), false);
    } catch (const Error &e) {
        ui::setMessage(m_backupMessage, e.message());
        return false;
    }
    return true;
}

void BackupTab::chooseFolder()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Back up to"), QDir::homePath());
    if (!folder.isEmpty())
        backUpTo(folder);
}

void BackupTab::openFolder()
{
    const QString folder = m_services.backup().backupDirectory();
    QDir().mkpath(folder);
    QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
}

void BackupTab::browse()
{
    QString start = m_file->text();
    if (start.isEmpty())
        start = m_services.backup().backupDirectory();
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose a backup"), start,
                                                      tr("Restaurant Manager backups (*.db);;All files (*)"));
    if (path.isEmpty())
        return;
    m_file->setText(QDir::toNativeSeparators(path));
    checkFile(path);
}

void BackupTab::checkChosen()
{
    checkFile(m_file->text().trimmed());
}

bool BackupTab::checkFile(const QString &path)
{
    m_file->blockSignals(true);
    m_file->setText(QDir::toNativeSeparators(path));
    m_file->blockSignals(false);
    ui::setMessage(m_restoreMessage, QString());
    if (path.isEmpty()) {
        m_check->setText(tr("Choose a backup file first."));
        return false;
    }
    BackupCheck c;
    {
        ui::BusyCursor busy;
        c = BackupService::check(path);
    }
    if (!c.ok) {
        m_check->setText(tr("This backup can't be restored:\n%1").arg(c.problems.join(QLatin1Char('\n'))));
        m_restore->setEnabled(false);
        m_checkedFile.clear();
        return false;
    }
    m_check->setText(tr("The backup passed every check: %1, signed in as %2, last changed %3. It holds %4 "
                        "ingredients, %5 dishes, %6 days of sales and %7 deliveries.")
                         .arg(c.restaurantName.isEmpty() ? tr("(no restaurant name)") : c.restaurantName, c.username,
                              c.lastChange.isValid() ? localTime(c.lastChange) : tr("unknown"))
                         .arg(c.ingredients)
                         .arg(c.dishes)
                         .arg(c.salesDays)
                         .arg(c.deliveries));
    m_checkedFile = path;
    m_restore->setEnabled(true);
    return true;
}

bool BackupTab::restore(const QString &password)
{
    if (m_checkedFile.isEmpty()) {
        ui::setMessage(m_restoreMessage, tr("Check the backup first."));
        return false;
    }
    try {
        int wait = 0;
        switch (m_services.account().confirmPassword(password, &wait)) {
        case AccountService::Result::Ok:
            break;
        case AccountService::Result::Wrong:
            ui::setMessage(m_restoreMessage, tr("That password is wrong."));
            return false;
        case AccountService::Result::MustWait:
            ui::setMessage(m_restoreMessage, tr("Too many wrong passwords. Try again in %1.").arg(ui::formatWait(wait)));
            return false;
        }
        if (!ui::confirm(this, tr("Replace all the data on this PC with the backup %1?\n\nThe data as it is now is kept "
                                  "in the backup folder. Restaurant Manager will start again.")
                                   .arg(QFileInfo(m_checkedFile).fileName())))
            return false;
        ui::BusyCursor busy;
        m_services.backup().stageRestore(m_checkedFile);
    } catch (const Error &e) {
        ui::setMessage(m_restoreMessage, e.message());
        return false;
    }
    m_password->clear();
    ui::setMessage(m_restoreMessage, tr("The backup will be restored when Restaurant Manager starts again."), false);
    emit restoreStaged();
    return true;
}

void BackupTab::restoreClicked()
{
    restore(m_password->text());
}

void BackupTab::loadDemo()
{
    if (!ui::confirm(this, tr("Fill this database with two months of demo data? Only do this in a data folder used for "
                              "trying the app.")))
        return;
    try {
        ui::BusyCursor busy;
        DemoData::load(m_services);
        ui::setMessage(m_demoMessage, tr("Demo data loaded. Have a look at the Home and Reports pages."), false);
    } catch (const Error &e) {
        ui::setMessage(m_demoMessage, e.message());
    }
    refresh();
}

// --- AuditTab ---

AuditTab::AuditTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("auditTab"));
    const QDate today = localToday(services.clock());
    QVBoxLayout *layout = new QVBoxLayout(this);
    QHBoxLayout *filters = new QHBoxLayout;
    m_from = ui::dateEdit(today.addDays(-30));
    m_from->setObjectName(QStringLiteral("from"));
    m_to = ui::dateEdit(today);
    m_to->setObjectName(QStringLiteral("to"));
    m_action = new QComboBox;
    m_action->setObjectName(QStringLiteral("action"));
    m_action->addItem(tr("Everything"), QString());
    for (const QString &code : AuditLog::actions())
        m_action->addItem(AuditLog::actionName(code), code);
    m_search = new QLineEdit;
    m_search->setObjectName(QStringLiteral("search"));
    m_search->setPlaceholderText(tr("Search the details"));
    m_search->setClearButtonEnabled(true);
    filters->addWidget(ui::plainLabel(tr("From:")));
    filters->addWidget(m_from);
    filters->addWidget(ui::plainLabel(tr("To:")));
    filters->addWidget(m_to);
    filters->addWidget(ui::plainLabel(tr("What:")));
    filters->addWidget(m_action);
    filters->addWidget(m_search, 1);
    layout->addLayout(filters);
    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("auditTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << tr("When") << tr("What") << tr("Details"));
    m_table->setModel(m_model);
    m_table->setWordWrap(true);
    layout->addWidget(m_table, 1);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    layout->addWidget(m_summary);

    connect(m_from, &QDateEdit::dateChanged, this, &AuditTab::refresh);
    connect(m_to, &QDateEdit::dateChanged, this, &AuditTab::refresh);
    connect(m_action, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &AuditTab::refresh);
    connect(m_search, &QLineEdit::textChanged, this, &AuditTab::refresh);
    refresh();
}

void AuditTab::refresh()
{
    m_model->removeRows(0, m_model->rowCount());
    AuditLog::Filter filter;
    filter.from = m_from->date();
    filter.to = m_to->date();
    filter.action = m_action->currentData().toString();
    filter.text = m_search->text();
    try {
        const QList<AuditLog::Entry> entries = m_services.audit().search(filter);
        for (const AuditLog::Entry &e : entries) {
            m_model->appendRow(QList<QStandardItem *>() << ui::cell(localTime(e.at), false, e.id)
                                                        << ui::cell(AuditLog::actionName(e.action))
                                                        << ui::cell(e.details));
        }
        m_summary->setText(entries.size() >= filter.limit
                               ? tr("The newest %1 entries are shown. Narrow the dates or the search to see others.")
                                     .arg(filter.limit)
                               : tr("%n entr(ies).", nullptr, entries.size()));
    } catch (const Error &e) {
        m_summary->setText(e.message());
    }
    m_table->resizeColumnToContents(0);
    m_table->resizeColumnToContents(1);
}

} // namespace rm
