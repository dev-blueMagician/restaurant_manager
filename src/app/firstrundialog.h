#ifndef RM_FIRSTRUNDIALOG_H
#define RM_FIRSTRUNDIALOG_H

#include <QDialog>

class QLabel;
class QLineEdit;

namespace rm {

class Services;

// First run (FR-A1): the restaurant's name, and the manager's username and password. The three currencies are fixed
// (2026-12-10), so none is chosen here.
class FirstRunDialog : public QDialog
{
    Q_OBJECT

public:
    explicit FirstRunDialog(Services &services, QWidget *parent = nullptr);

private slots:
    void create();

private:
    Services &m_services;
    QLineEdit *m_restaurant;
    QLineEdit *m_username;
    QLineEdit *m_password;
    QLineEdit *m_again;
    QLabel *m_message;
};

} // namespace rm

#endif
