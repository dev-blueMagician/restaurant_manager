#include "keygenwindow.h"

#include "error.h"
#include "licence/issuelog.h"
#include "licence/licence.h"
#include "licence/machinecode.h"
#include "licence/vendorkeyfile.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace rm {

namespace {

QLabel *plainLabel(const QString &text = QString())
{
    QLabel *label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setText(text);
    return label;
}

class BusyCursor
{
public:
    BusyCursor() { QApplication::setOverrideCursor(Qt::WaitCursor); }
    ~BusyCursor() { QApplication::restoreOverrideCursor(); }
};

} // namespace

KeygenWindow::KeygenWindow(const QString &keyFilePath, QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle(tr("Restaurant Manager key generator"));
    QVBoxLayout *layout = new QVBoxLayout(this);

    QLabel *warning = plainLabel(tr("For the vendor only. Never give this program or its key file to a restaurant."));
    QFont bold = warning->font();
    bold.setBold(true);
    warning->setFont(bold);
    layout->addWidget(warning);

    // The private key file
    QGroupBox *fileBox = new QGroupBox(tr("Private key file"));
    QVBoxLayout *fileLayout = new QVBoxLayout(fileBox);
    m_fileLabel = plainLabel();
    m_fileLabel->setObjectName(QStringLiteral("keyFile"));
    m_fileLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    fileLayout->addWidget(m_fileLabel);
    m_stateLabel = plainLabel();
    m_stateLabel->setObjectName(QStringLiteral("keyState"));
    fileLayout->addWidget(m_stateLabel);
    QHBoxLayout *fileButtons = new QHBoxLayout;
    QPushButton *openButton = new QPushButton(tr("&Open key file..."));
    QPushButton *createButton = new QPushButton(tr("Create &new key pair..."));
    fileButtons->addWidget(openButton);
    fileButtons->addWidget(createButton);
    fileButtons->addStretch(1);
    fileLayout->addLayout(fileButtons);
    layout->addWidget(fileBox);

    // What to issue
    QGroupBox *issueBox = new QGroupBox(tr("Issue"));
    QFormLayout *form = new QFormLayout(issueBox);
    m_licenceKind = new QRadioButton(tr("&Licence key, from a machine code (20 characters)"));
    m_licenceKind->setObjectName(QStringLiteral("licenceKind"));
    m_licenceKind->setChecked(true);
    m_resetKind = new QRadioButton(tr("Password &reset code, from a reset request (30 characters)"));
    m_resetKind->setObjectName(QStringLiteral("resetKind"));
    form->addRow(m_licenceKind);
    form->addRow(m_resetKind);
    m_code = new QLineEdit;
    m_code->setObjectName(QStringLiteral("code"));
    m_code->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    form->addRow(tr("&Code from the restaurant:"), m_code);
    m_note = new QLineEdit;
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setPlaceholderText(tr("For example the restaurant's name"));
    m_note->setMaxLength(200);
    form->addRow(tr("Note for the lo&g:"), m_note);
    m_identityChecked = new QCheckBox(tr("I have &confirmed who is asking for this password reset"));
    m_identityChecked->setObjectName(QStringLiteral("identityChecked"));
    form->addRow(m_identityChecked);
    m_issue = new QPushButton(tr("&Issue"));
    m_issue->setObjectName(QStringLiteral("issue"));
    m_issue->setDefault(true);
    form->addRow(m_issue);
    layout->addWidget(issueBox);

    // The result
    QGroupBox *resultBox = new QGroupBox(tr("Result"));
    QVBoxLayout *resultLayout = new QVBoxLayout(resultBox);
    m_result = new QPlainTextEdit;
    m_result->setObjectName(QStringLiteral("result"));
    m_result->setReadOnly(true);
    m_result->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_result->setFixedHeight(m_result->fontMetrics().lineSpacing() * 4 + 12);
    resultLayout->addWidget(m_result);
    QHBoxLayout *resultButtons = new QHBoxLayout;
    m_copy = new QPushButton(tr("Co&py"));
    m_save = new QPushButton(tr("&Save as file..."));
    resultButtons->addWidget(m_copy);
    resultButtons->addWidget(m_save);
    resultButtons->addStretch(1);
    resultLayout->addLayout(resultButtons);
    layout->addWidget(resultBox);

    m_message = plainLabel();
    m_message->setObjectName(QStringLiteral("message"));
    m_message->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_message);

    connect(openButton, &QPushButton::clicked, this, &KeygenWindow::openKeyFile);
    connect(createButton, &QPushButton::clicked, this, &KeygenWindow::createKeyFile);
    connect(m_issue, &QPushButton::clicked, this, &KeygenWindow::issue);
    connect(m_code, &QLineEdit::returnPressed, this, &KeygenWindow::issue);
    connect(m_copy, &QPushButton::clicked, this, &KeygenWindow::copyResult);
    connect(m_save, &QPushButton::clicked, this, &KeygenWindow::saveResult);
    connect(m_licenceKind, &QRadioButton::toggled, this, &KeygenWindow::updateState);
    connect(m_result, &QPlainTextEdit::textChanged, this, &KeygenWindow::updateState);

    m_keyFilePath = keyFilePath;
    updateState();
    resize(680, sizeHint().height());
}

KeygenWindow::~KeygenWindow()
{
}

QString KeygenWindow::logPath() const
{
    return QDir(QFileInfo(m_keyFilePath).absolutePath()).filePath(QString::fromLatin1(licence::kIssueLogFileName));
}

bool KeygenWindow::isUnlocked() const
{
    return m_key != nullptr;
}

void KeygenWindow::setKeyFilePath(const QString &path)
{
    m_key.reset();
    m_keyFilePath = path;
    emit keyFilePathChanged(path);
    updateState();
}

void KeygenWindow::updateState()
{
    if (m_keyFilePath.isEmpty())
        m_fileLabel->setText(tr("No key file chosen. Open your key file, or create a key pair if you have none."));
    else
        m_fileLabel->setText(QDir::toNativeSeparators(m_keyFilePath));

    if (m_key)
        m_stateLabel->setText(tr("Unlocked. Public key: %1")
                                  .arg(QString::fromLatin1(m_key->publicKey().toHex())));
    else
        m_stateLabel->setText(tr("Locked. The passphrase is asked for when you issue something."));

    m_identityChecked->setEnabled(m_resetKind->isChecked());
    const bool hasResult = !m_result->toPlainText().isEmpty();
    m_copy->setEnabled(hasResult);
    m_save->setEnabled(hasResult);
}

void KeygenWindow::showError(const QString &message)
{
    m_message->setText(message);
}

void KeygenWindow::createKeyFile()
{
    const QString defaultPath = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                                    .filePath(QStringLiteral("RMKeygen/vendor_private.key"));
    QDir().mkpath(QFileInfo(defaultPath).absolutePath());
    const QString path = QFileDialog::getSaveFileName(this, tr("Create vendor key file"), defaultPath,
                                                      tr("Vendor key files (*.key)"));
    if (path.isEmpty())
        return;
    if (QFileInfo::exists(path)) {
        showError(tr("%1 already exists. A key file is never overwritten.").arg(QDir::toNativeSeparators(path)));
        return;
    }

    bool ok = false;
    const QString passphrase = QInputDialog::getText(
        this, tr("Choose a passphrase"),
        tr("Choose a passphrase of at least %1 characters. The key file can't be used without it, and nobody can "
           "recover it.")
            .arg(licence::kMinPassphraseLength),
        QLineEdit::Password, QString(), &ok);
    if (!ok)
        return;
    const QString again = QInputDialog::getText(this, tr("Choose a passphrase"), tr("Type the passphrase again."),
                                                QLineEdit::Password, QString(), &ok);
    if (!ok)
        return;
    if (passphrase != again) {
        showError(tr("The two passphrases are different. Nothing was created."));
        return;
    }

    QByteArray publicKey;
    try {
        BusyCursor busy;
        publicKey = licence::VendorKeyFile::create(path, passphrase);
        QSaveFile publicFile(QDir(QFileInfo(path).absolutePath()).filePath(QStringLiteral("vendor_public_key.txt")));
        if (publicFile.open(QIODevice::WriteOnly)) {
            publicFile.write(licence::publicKeyLine(publicKey).toLatin1() + "\r\n");
            publicFile.commit();
        }
    } catch (const Error &e) {
        showError(e.message());
        return;
    }

    setKeyFilePath(path);
    QString error;
    unlockWith(passphrase, &error);
    m_result->setPlainText(licence::publicKeyLine(publicKey));
    showError(tr("Key pair created. Put the line above in src/core/licence/vendorpublickey.h in place of the zeros, "
                 "then rebuild Restaurant Manager. It is also saved as vendor_public_key.txt beside the key file.\n\n"
                 "Keep a copy of the key file and its passphrase somewhere safe and offline. If either is lost, no "
                 "new licence keys can be issued for that build."));
}

void KeygenWindow::openKeyFile()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Open vendor key file"), m_keyFilePath,
                                                      tr("Vendor key files (*.key);;All files (*)"));
    if (path.isEmpty())
        return;
    setKeyFilePath(path);
    showError(QString());
}

bool KeygenWindow::unlockWith(const QString &passphrase, QString *error)
{
    try {
        BusyCursor busy;
        m_key.reset(licence::VendorKeyFile::open(m_keyFilePath, passphrase));
    } catch (const Error &e) {
        *error = e.message();
        updateState();
        return false;
    }
    updateState();
    return true;
}

bool KeygenWindow::unlock()
{
    if (m_key)
        return true;
    if (m_keyFilePath.isEmpty() || !QFileInfo::exists(m_keyFilePath)) {
        showError(tr("Open your key file first, or create a key pair."));
        return false;
    }
    bool ok = false;
    const QString passphrase = QInputDialog::getText(this, tr("Unlock key file"), tr("Passphrase for the key file:"),
                                                     QLineEdit::Password, QString(), &ok);
    if (!ok)
        return false;
    QString error;
    if (!unlockWith(passphrase, &error)) {
        showError(error);
        return false;
    }
    return true;
}

void KeygenWindow::issue()
{
    const QString note = m_note->text().simplified();
    const bool reset = m_resetKind->isChecked();
    QString machineCode;
    QString request;

    if (reset) {
        if (!licence::parseResetRequest(m_code->text(), &request, &machineCode)) {
            showError(tr("That isn't a valid reset request code. It has 30 characters; check it for typing "
                         "mistakes."));
            return;
        }
        if (!m_identityChecked->isChecked()) {
            showError(tr("A reset code lets whoever has that PC set a new password. Confirm who is asking, then tick "
                         "the box."));
            return;
        }
    } else {
        machineCode = MachineCode::parse(m_code->text());
        if (machineCode.isEmpty()) {
            showError(tr("That isn't a valid machine code. It has 20 characters; check it for typing mistakes."));
            return;
        }
    }
    if (note.isEmpty()) {
        showError(tr("Enter a note for the log, such as the restaurant's name."));
        return;
    }
    if (!unlock())
        return;

    try {
        const QString output = reset ? licence::issueResetCode(request, m_key->secretKey())
                                     : licence::issueLicenceKey(machineCode, m_key->secretKey());
        // Logged first, so nothing is handed out without a record of it.
        licence::appendIssueLog(logPath(), QDateTime::currentDateTime(),
                                reset ? QStringLiteral("reset") : QStringLiteral("licence"),
                                MachineCode::format(machineCode), note);
        m_result->setPlainText(output);
    } catch (const Error &e) {
        showError(e.message());
        return;
    }
    m_identityChecked->setChecked(false);
    showError(reset ? tr("Reset code issued for machine %1 and logged.").arg(MachineCode::format(machineCode))
                    : tr("Licence key issued for machine %1 and logged.").arg(MachineCode::format(machineCode)));
}

void KeygenWindow::copyResult()
{
    QApplication::clipboard()->setText(m_result->toPlainText());
}

void KeygenWindow::saveResult()
{
    const bool reset = m_resetKind->isChecked();
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save"), reset ? QStringLiteral("reset_code.txt") : QStringLiteral("licence.key"),
        reset ? tr("Text files (*.txt)") : tr("Licence keys (*.key)"));
    if (path.isEmpty())
        return;
    try {
        licence::writeKeyFile(path, m_result->toPlainText());
    } catch (const Error &e) {
        showError(e.message());
    }
}

} // namespace rm
