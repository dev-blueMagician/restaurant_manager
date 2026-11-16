#ifndef RM_BACKUPTAB_H
#define RM_BACKUPTAB_H

#include <QWidget>

class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QStandardItemModel;
class QTableView;

namespace rm {

class Services;

// Settings > Backup (section 10): the automatic backups, backing up to any folder, restoring, and the demo data.
class BackupTab : public QWidget
{
    Q_OBJECT

public:
    explicit BackupTab(Services &services, QWidget *parent = nullptr);

    // For tests and the buttons.
    bool backUpTo(const QString &folder);
    bool checkFile(const QString &path);
    bool restore(const QString &password);

public slots:
    void refresh();

signals:
    // A restore is staged; the app must restart to put it in place.
    void restoreStaged();

private slots:
    void chooseFolder();
    void openFolder();
    void browse();
    void checkChosen();
    void restoreClicked();
    void loadDemo();

private:
    Services &m_services;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLabel *m_folder;
    QLabel *m_backupMessage;
    QLineEdit *m_file;
    QLabel *m_check;
    QLineEdit *m_password;
    QPushButton *m_restore;
    QLabel *m_restoreMessage;
    QPushButton *m_demo;
    QLabel *m_demoMessage;
    QString m_checkedFile;
};

// Settings > Audit log (FR-A6): what was done and when, filtered.
class AuditTab : public QWidget
{
    Q_OBJECT

public:
    explicit AuditTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private:
    Services &m_services;
    QDateEdit *m_from;
    QDateEdit *m_to;
    QComboBox *m_action;
    QLineEdit *m_search;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLabel *m_summary;
};

} // namespace rm

#endif
