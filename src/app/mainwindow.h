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
        PageCustomers,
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
    // Returned when the user signs out, so that someone else can sign in (FR-U3).
    static const int kSignOutExitCode = 0x5349474E;

    // FR-U4: whether the signed-in user may see a page. A clerk sees the pages an admin has given clerks
    // (AccountService::clerkAccess(), by default Daily sales and Customers), and never Settings.
    bool canSee(int page) const;

signals:
    void lockRequested();
    void idleMinutesChanged(int minutes);
    // A backup will be restored when the app starts again.
    void restartRequested();
    // The user pressed Sign out.
    void signOutRequested();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void refreshHeader();
    void changePassword();

private:
    void restoreWindowState();
    void saveWindowState();

    Services &m_services;
    QListWidget *m_navigation;
    QStackedWidget *m_pages;
    QList<QWidget *> m_pageWidgets; // each page, inside the scroll area m_pages holds
    QLabel *m_restaurant;
    QLabel *m_user;
};

} // namespace rm

#endif
