#ifndef RM_ROOMSTAB_H
#define RM_ROOMSTAB_H

#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

namespace rm {

class Services;

// Settings > Rooms and tables (FR-R6): the rooms on the left, the chosen room's tables on the right.
class RoomsTab : public QWidget
{
    Q_OBJECT

public:
    explicit RoomsTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void roomChosen();
    void tableChosen();
    void addRoom();
    void renameRoom();
    void toggleRoom();
    void deleteRoom();
    void addTable();
    void changeTable();
    void toggleTable();
    void deleteTable();

private:
    qint64 roomId() const;
    qint64 tableId() const;
    void fillTables(qint64 select);
    void moveRoom(int delta);
    void moveTable(int delta);

    Services &m_services;
    QListWidget *m_rooms;
    QLineEdit *m_roomName;
    QPushButton *m_toggleRoom;
    QListWidget *m_tables;
    QLabel *m_tablesTitle;
    QLineEdit *m_tableName;
    QSpinBox *m_seats;
    QPushButton *m_toggleTable;
    QLabel *m_message;
};

} // namespace rm

#endif
