#ifndef RM_MAINWINDOW_H
#define RM_MAINWINDOW_H

#include <QMainWindow>

class QLabel;
class QListWidget;
class QStackedWidget;

namespace rm {

class Services;

// The main window (section 13): navigation on the left, the chosen page on the right, and Lock in the corner.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    enum Page {
        PageHome,
        PageDailySales,
        PageStock,
        PageRecipes,
        PageSuppliers,
        PagePurchasing,
        PageFinance,
        PageReports,
        PageSettings,
        PageCount
    };

    explicit MainWindow(Services &services, QWidget *parent = nullptr);
    ~MainWindow() override;

    void showPage(int page);
    int currentPage() const;
    QWidget *page(int page) const;

    // Returned by QApplication::exec() when the app must start again, after a restore was staged.
    static const int kRestartExitCode = 0x52455354;

signals:
    void lockRequested();
    void idleMinutesChanged(int minutes);
    // A backup will be restored when the app starts again.
    void restartRequested();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void refreshHeader();

private:
    void restoreWindowState();
    void saveWindowState();

    Services &m_services;
    QListWidget *m_navigation;
    QStackedWidget *m_pages;
    QLabel *m_restaurant;
    QLabel *m_user;
};

} // namespace rm

#endif
