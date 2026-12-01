#include "lockscreen.h"
#include "texts.h"

#include "account.h"
#include "audit.h"
#include "error.h"
#include "services.h"
#include "settings.h"
#include "uihelpers.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDialogButtonBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtDebug>

namespace rm {

namespace {

// Covers one window while the app is locked, so nothing on it can be read.
class LockCover : public QWidget
{
public:
    explicit LockCover(QWidget *window)
        : QWidget(window)
    {
        setObjectName(QStringLiteral("lockCover"));
        setAttribute(Qt::WA_NoMousePropagation);
        setFocusPolicy(Qt::NoFocus);
        setGeometry(window->rect());
        window->installEventFilter(this);
        raise();
        show();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == parentWidget()) {
            if (event->type() == QEvent::Resize)
                setGeometry(parentWidget()->rect());
            else if (event->type() == QEvent::ChildAdded)
                QTimer::singleShot(0, this, [this]() { raise(); });
        }
        return false;
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), palette().color(QPalette::Window));
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(rect(), Qt::AlignCenter, T("lockscreen.locked"));
    }
};

} // namespace

LockDialog::LockDialog(AccountService &account, QWidget *parent)
    : QDialog(parent)
    , m_account(account)
{
    // A title bar without a close button: the dialog only goes away when the password is right.
    setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint);
    setWindowTitle(T("lockscreen.locked"));
    setObjectName(QStringLiteral("lockDialog"));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(ui::brandBanner());
    layout->addWidget(ui::headingLabel(T("lockscreen.restaurant_manager_is_locked")));
    QString username;
    try {
        username = account.username();
    } catch (const Error &) {
    }
    QLabel *prompt = ui::plainLabel(T("lockscreen.enter_password_for_to_carry")
                                        .arg(username));
    prompt->setWordWrap(true);
    layout->addWidget(prompt);

    m_password = ui::passwordEdit();
    m_password->setObjectName(QStringLiteral("password"));
    layout->addWidget(m_password);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    m_unlock = buttons->addButton(T("lockscreen.unlock"), QDialogButtonBox::AcceptRole);
    m_unlock->setObjectName(QStringLiteral("unlock"));
    m_unlock->setDefault(true);
    QPushButton *quit = buttons->addButton(T("lockscreen.quit_restaurant_manager"), QDialogButtonBox::DestructiveRole);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &LockDialog::tryUnlock);
    connect(quit, &QPushButton::clicked, this, &LockDialog::quitApp);

    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &LockDialog::updateWait);

    m_password->setFocus();
    resize(420, sizeHint().height());
    updateWait();
}

void LockDialog::reject()
{
    // Escape doesn't close the lock screen.
}

void LockDialog::closeEvent(QCloseEvent *event)
{
    event->ignore();
}

void LockDialog::tryUnlock()
{
    int wait = 0;
    AccountService::Result result = AccountService::Result::Wrong;
    try {
        ui::BusyCursor busy;
        result = m_account.unlock(m_password->text(), &wait);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    m_password->clear();
    if (result == AccountService::Result::Ok) {
        ui::setMessage(m_message, QString());
        emit unlocked();
        return;
    }
    if (result == AccountService::Result::Wrong)
        ui::setMessage(m_message, T("lockscreen.password_is_wrong"));
    updateWait();
}

void LockDialog::updateWait()
{
    int wait = 0;
    try {
        wait = m_account.secondsToWait();
    } catch (const Error &) {
    }
    if (wait > 0) {
        m_unlock->setEnabled(false);
        ui::setMessage(m_message, T("lockscreen.too_many_wrong_tries_in")
                                      .arg(ui::formatWait(wait)));
        if (!m_timer.isActive())
            m_timer.start();
        return;
    }
    if (m_timer.isActive()) {
        m_timer.stop();
        ui::setMessage(m_message, QString());
    }
    m_unlock->setEnabled(true);
}

void LockDialog::quitApp()
{
    if (!ui::confirm(this, T("lockscreen.quit_restaurant_manager_anything_not")))
        return;
    QCoreApplication::exit(0);
}

IdleLock::IdleLock(Services &services, QWidget *mainWindow, QObject *parent)
    : QObject(parent)
    , m_services(services)
    , m_mainWindow(mainWindow)
    , m_timeoutMs(qint64(Settings::kDefaultIdleLockMinutes) * 60000)
    , m_locked(false)
{
    m_sinceInput.start();
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &IdleLock::checkIdle);
    m_timer.start();
    QCoreApplication::instance()->installEventFilter(this);
}

IdleLock::~IdleLock()
{
    QCoreApplication::instance()->removeEventFilter(this);
    removeCovers();
    delete m_dialog.data();
}

int IdleLock::coverCount() const
{
    int count = 0;
    for (const QPointer<QWidget> &cover : m_covers) {
        if (cover)
            ++count;
    }
    return count;
}

void IdleLock::setTimeoutMinutes(int minutes)
{
    m_timeoutMs = qint64(qBound(Settings::kMinIdleLockMinutes, minutes, Settings::kMaxIdleLockMinutes)) * 60000;
}

bool IdleLock::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::KeyPress: {
        const QKeyEvent *key = static_cast<const QKeyEvent *>(event);
        const int mask = Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier;
        if (!m_locked && key->key() == Qt::Key_L && (int(key->modifiers()) & mask) == int(Qt::ControlModifier)) {
            lock();
            return true;
        }
        m_sinceInput.restart();
        break;
    }
    case QEvent::KeyRelease:
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseMove:
    case QEvent::Wheel:
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
        m_sinceInput.restart();
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

void IdleLock::checkIdle()
{
    if (!m_locked && m_sinceInput.elapsed() >= m_timeoutMs)
        lock();
}

void IdleLock::lock()
{
    if (m_locked)
        return;
    m_locked = true;
    m_focus = QApplication::focusWidget();

    // Menus and drop-down lists would stay on top of the covers, so close them.
    for (int i = 0; i < 10 && QApplication::activePopupWidget(); ++i)
        QApplication::activePopupWidget()->close();

    coverWindows();

    // On top of any dialog that is open, so it gets the keyboard.
    QWidget *parent = QApplication::activeModalWidget();
    if (!parent)
        parent = m_mainWindow;
    m_dialog = new LockDialog(m_services.account(), parent);
    connect(m_dialog.data(), &LockDialog::unlocked, this, &IdleLock::onUnlocked);
    m_dialog->setWindowModality(Qt::ApplicationModal);
    m_dialog->show();
    m_dialog->raise();
    m_dialog->activateWindow();

    try {
        m_services.audit().record(audit::Locked);
    } catch (const Error &e) {
        qWarning() << "Could not record the lock:" << e.what();
    }
    emit lockedChanged(true);
}

void IdleLock::onUnlocked()
{
    removeCovers();
    if (m_dialog) {
        m_dialog->hide();
        m_dialog->deleteLater();
        m_dialog = nullptr;
    }
    m_locked = false;
    m_sinceInput.restart();
    if (m_focus) {
        m_focus->activateWindow();
        m_focus->setFocus();
    }
    emit lockedChanged(false);
}

void IdleLock::coverWindows()
{
    const QWidgetList windows = QApplication::topLevelWidgets();
    for (QWidget *window : windows) {
        if (!window->isVisible() || window == m_dialog)
            continue;
        const Qt::WindowType type = window->windowType();
        if (type == Qt::Popup || type == Qt::ToolTip || type == Qt::Desktop)
            continue;
        m_covers << QPointer<QWidget>(new LockCover(window));
    }
}

void IdleLock::removeCovers()
{
    for (const QPointer<QWidget> &cover : m_covers)
        delete cover.data();
    m_covers.clear();
}

} // namespace rm
