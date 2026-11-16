#ifndef RM_LISTSTAB_H
#define RM_LISTSTAB_H

#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace rm {

class Services;

// Settings > Lists: ingredient categories, storage locations, waste reasons and expense categories (section 10).
class ListsTab : public QWidget
{
    Q_OBJECT

public:
    explicit ListsTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void selectionChanged();
    void add();
    void rename();
    void toggleActive();
    void remove();

private:
    qint64 selectedId() const;

    Services &m_services;
    QComboBox *m_kind;
    QListWidget *m_items;
    QLineEdit *m_name;
    QPushButton *m_toggle;
    QLabel *m_message;
};

} // namespace rm

#endif
