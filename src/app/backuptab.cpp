#include "backuptab.h"
#include "texts.h"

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
        return T("backuptab.kb").arg((bytes + 1023) / 1024);
    return T("backuptab.mb").arg(formatScaled(mulDiv(bytes, 10, 1024 * 1024), 1, 1));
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

    QGroupBox *automatic = new QGroupBox(T("backuptab.backups"));
    QVBoxLayout *automaticLayout = new QVBoxLayout(automatic);
    m_folder = ui::plainLabel();
    m_folder->setObjectName(QStringLiteral("backupFolder"));
    m_folder->setWordWrap(true);
    automaticLayout->addWidget(m_folder);
    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("backupsTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("backuptab.backup") << T("backuptab.made") << T("backuptab.size"));
    m_table->setModel(m_model);
    automaticLayout->addWidget(m_table, 1);
    QHBoxLayout *backupButtons = new QHBoxLayout;
    QPushButton *now = new QPushButton(T("backuptab.back_up_now_to_folder"));
    now->setObjectName(QStringLiteral("backUpNow"));
    now->setToolTip(T("backuptab.for_example_to_usb_stick"));
    QPushButton *open = new QPushButton(T("backuptab.open_backup_folder"));
    open->setObjectName(QStringLiteral("openFolder"));
    backupButtons->addWidget(now);
    backupButtons->addWidget(open);
    backupButtons->addStretch(1);
    automaticLayout->addLayout(backupButtons);
    m_backupMessage = ui::messageLabel();
    automaticLayout->addWidget(m_backupMessage);
    layout->addWidget(automatic, 1);

    QGroupBox *restoreBox = new QGroupBox(T("backuptab.restore"));
    QFormLayout *restoreForm = new QFormLayout(restoreBox);
    QLabel *help = ui::hintLabel(T("backuptab.restoring_replaces_all_data_on"));
    help->setWordWrap(true);
    restoreForm->addRow(help);
    m_file = new QLineEdit;
    m_file->setObjectName(QStringLiteral("restoreFile"));
    QPushButton *browseButton = new QPushButton(T("backuptab.browse"));
    browseButton->setObjectName(QStringLiteral("browse"));
    QPushButton *checkButton = new QPushButton(T("backuptab.check"));
    checkButton->setObjectName(QStringLiteral("check"));
    QHBoxLayout *fileRow = new QHBoxLayout;
    fileRow->addWidget(m_file, 1);
    fileRow->addWidget(browseButton);
    fileRow->addWidget(checkButton);
    restoreForm->addRow(T("backuptab.backup_file"), fileRow);
    m_check = ui::plainLabel();
    m_check->setObjectName(QStringLiteral("checkResult"));
    m_check->setWordWrap(true);
    restoreForm->addRow(m_check);
    m_password = ui::passwordEdit();
    m_password->setObjectName(QStringLiteral("restorePassword"));
    m_restore = new QPushButton(T("backuptab.restore_2"));
    m_restore->setObjectName(QStringLiteral("restore"));
    m_restore->setEnabled(false);
    QHBoxLayout *passwordRow = new QHBoxLayout;
    passwordRow->addWidget(m_password, 1);
    passwordRow->addWidget(m_restore);
    restoreForm->addRow(T("backuptab.your_password"), passwordRow);
    m_restoreMessage = ui::messageLabel();
    restoreForm->addRow(m_restoreMessage);
    layout->addWidget(restoreBox);

    QGroupBox *demo = new QGroupBox(T("backuptab.demo_data"));
    QVBoxLayout *demoLayout = new QVBoxLayout(demo);
    QLabel *demoHelp = ui::hintLabel(T("backuptab.to_try_restaurant_manager_fill"));
    demoHelp->setWordWrap(true);
    demoLayout->addWidget(demoHelp);
    m_demo = new QPushButton(T("backuptab.load_demo_data"));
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
        m_folder->setText(T("backuptab.backup_is_made_automatically_in")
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
        ui::setMessage(m_backupMessage, T("backuptab.backed_up_to").arg(QDir::toNativeSeparators(path)), false);
    } catch (const Error &e) {
        ui::setMessage(m_backupMessage, e.message());
        return false;
    }
    return true;
}

void BackupTab::chooseFolder()
{
    const QString folder = QFileDialog::getExistingDirectory(this, T("backuptab.back_up_to"), QDir::homePath());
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
    const QString path = QFileDialog::getOpenFileName(this, T("backuptab.choose_backup"), start,
                                                      T("backuptab.restaurant_manager_backups_db_all"));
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
        m_check->setText(T("backuptab.choose_backup_file_first"));
        return false;
    }
    BackupCheck c;
    {
        ui::BusyCursor busy;
        c = BackupService::check(path);
    }
    if (!c.ok) {
        m_check->setText(T("backuptab.this_backup_can_t_be").arg(c.problems.join(QLatin1Char('\n'))));
        m_restore->setEnabled(false);
        m_checkedFile.clear();
        return false;
    }
    m_check->setText(T("backuptab.backup_passed_every_check_signed")
                         .arg(c.restaurantName.isEmpty() ? T("backuptab.no_restaurant_name") : c.restaurantName, c.username,
                              c.lastChange.isValid() ? localTime(c.lastChange) : T("backuptab.unknown"))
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
        ui::setMessage(m_restoreMessage, T("backuptab.check_backup_first"));
        return false;
    }
    try {
        int wait = 0;
        switch (m_services.account().confirmPassword(password, &wait)) {
        case AccountService::Result::Ok:
            break;
        case AccountService::Result::Wrong:
            ui::setMessage(m_restoreMessage, T("backuptab.that_password_is_wrong"));
            return false;
        case AccountService::Result::MustWait:
            ui::setMessage(m_restoreMessage, T("backuptab.too_many_wrong_passwords_try").arg(ui::formatWait(wait)));
            return false;
        }
        if (!ui::confirm(this, T("backuptab.replace_all_data_on_this")
                                   .arg(QFileInfo(m_checkedFile).fileName())))
            return false;
        ui::BusyCursor busy;
        m_services.backup().stageRestore(m_checkedFile);
    } catch (const Error &e) {
        ui::setMessage(m_restoreMessage, e.message());
        return false;
    }
    m_password->clear();
    ui::setMessage(m_restoreMessage, T("backuptab.backup_will_be_restored_when"), false);
    emit restoreStaged();
    return true;
}

void BackupTab::restoreClicked()
{
    restore(m_password->text());
}

void BackupTab::loadDemo()
{
    if (!ui::confirm(this, T("backuptab.fill_this_database_with_two")))
        return;
    try {
        ui::BusyCursor busy;
        DemoData::load(m_services);
        ui::setMessage(m_demoMessage, T("backuptab.demo_data_loaded_have_look"), false);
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
    m_action->addItem(T("backuptab.everything"), QString());
    for (const QString &code : AuditLog::actions())
        m_action->addItem(AuditLog::actionName(code), code);
    m_search = new QLineEdit;
    m_search->setObjectName(QStringLiteral("search"));
    m_search->setPlaceholderText(T("backuptab.search_details"));
    m_search->setClearButtonEnabled(true);
    filters->addWidget(ui::plainLabel(T("backuptab.from")));
    filters->addWidget(m_from);
    filters->addWidget(ui::plainLabel(T("backuptab.to")));
    filters->addWidget(m_to);
    filters->addWidget(ui::plainLabel(T("backuptab.what")));
    filters->addWidget(m_action);
    filters->addWidget(m_search, 1);
    layout->addLayout(filters);
    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("auditTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("backuptab.when") << T("backuptab.who") << T("backuptab.what_2")
                                                     << T("backuptab.details"));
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
                                                        << ui::cell(e.username)
                                                        << ui::cell(AuditLog::actionName(e.action))
                                                        << ui::cell(e.details));
        }
        m_summary->setText(entries.size() >= filter.limit
                               ? T("backuptab.newest_entries_are_shown_narrow")
                                     .arg(filter.limit)
                               : T("backuptab.entries", entries.size()));
    } catch (const Error &e) {
        m_summary->setText(e.message());
    }
    m_table->resizeColumnToContents(0);
    m_table->resizeColumnToContents(1);
    m_table->resizeColumnToContents(2);
}

} // namespace rm
