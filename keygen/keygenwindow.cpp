#include "keygenwindow.h"
#include "texts.h"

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
    setWindowTitle(T("keygen.restaurant_manager_key_generator"));
    QVBoxLayout *layout = new QVBoxLayout(this);

    QLabel *warning = plainLabel(T("keygen.for_vendor_only_never_give"));
    QFont bold = warning->font();
    bold.setBold(true);
    warning->setFont(bold);
    layout->addWidget(warning);

    // The private key file
    QGroupBox *fileBox = new QGroupBox(T("keygen.private_key_file"));
    QVBoxLayout *fileLayout = new QVBoxLayout(fileBox);
    m_fileLabel = plainLabel();
    m_fileLabel->setObjectName(QStringLiteral("keyFile"));
    m_fileLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    fileLayout->addWidget(m_fileLabel);
    m_stateLabel = plainLabel();
    m_stateLabel->setObjectName(QStringLiteral("keyState"));
    fileLayout->addWidget(m_stateLabel);
    QHBoxLayout *fileButtons = new QHBoxLayout;
    QPushButton *openButton = new QPushButton(T("keygen.open_key_file"));
    QPushButton *createButton = new QPushButton(T("keygen.create_new_key_pair"));
    fileButtons->addWidget(openButton);
    fileButtons->addWidget(createButton);
    fileButtons->addStretch(1);
    fileLayout->addLayout(fileButtons);
    layout->addWidget(fileBox);

    // What to issue
    QGroupBox *issueBox = new QGroupBox(T("keygen.issue"));
    QFormLayout *form = new QFormLayout(issueBox);
    m_licenceKind = new QRadioButton(T("keygen.licence_key_from_machine_code"));
    m_licenceKind->setObjectName(QStringLiteral("licenceKind"));
    m_licenceKind->setChecked(true);
    m_resetKind = new QRadioButton(T("keygen.password_reset_code_from_reset"));
    m_resetKind->setObjectName(QStringLiteral("resetKind"));
    form->addRow(m_licenceKind);
    form->addRow(m_resetKind);
    m_code = new QLineEdit;
    m_code->setObjectName(QStringLiteral("code"));
    m_code->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    form->addRow(T("keygen.code_from_restaurant"), m_code);
    m_note = new QLineEdit;
    m_note->setObjectName(QStringLiteral("note"));
    m_note->setPlaceholderText(T("keygen.for_example_restaurant_s_name"));
    m_note->setMaxLength(200);
    form->addRow(T("keygen.note_for_log"), m_note);
    m_identityChecked = new QCheckBox(T("keygen.i_have_confirmed_who_is"));
    m_identityChecked->setObjectName(QStringLiteral("identityChecked"));
    form->addRow(m_identityChecked);
    m_issue = new QPushButton(T("keygen.issue_2"));
    m_issue->setObjectName(QStringLiteral("issue"));
    m_issue->setDefault(true);
    form->addRow(m_issue);
    layout->addWidget(issueBox);

    // The result
    QGroupBox *resultBox = new QGroupBox(T("keygen.result"));
    QVBoxLayout *resultLayout = new QVBoxLayout(resultBox);
    m_result = new QPlainTextEdit;
    m_result->setObjectName(QStringLiteral("result"));
    m_result->setReadOnly(true);
    m_result->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_result->setFixedHeight(m_result->fontMetrics().lineSpacing() * 4 + 12);
    resultLayout->addWidget(m_result);
    QHBoxLayout *resultButtons = new QHBoxLayout;
    m_copy = new QPushButton(T("keygen.copy"));
    m_save = new QPushButton(T("keygen.save_as_file"));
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
        m_fileLabel->setText(T("keygen.no_key_file_chosen_open"));
    else
        m_fileLabel->setText(QDir::toNativeSeparators(m_keyFilePath));

    if (m_key)
        m_stateLabel->setText(T("keygen.unlocked_public_key")
                                  .arg(QString::fromLatin1(m_key->publicKey().toHex())));
    else
        m_stateLabel->setText(T("keygen.locked_passphrase_is_asked_for"));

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
    const QString path = QFileDialog::getSaveFileName(this, T("keygen.create_vendor_key_file"), defaultPath,
                                                      T("keygen.vendor_key_files_key"));
    if (path.isEmpty())
        return;
    if (QFileInfo::exists(path)) {
        showError(T("keygen.already_exists_key_file_is").arg(QDir::toNativeSeparators(path)));
        return;
    }

    bool ok = false;
    const QString passphrase = QInputDialog::getText(
        this, T("keygen.choose_passphrase"),
        T("keygen.choose_passphrase_of_at_least")
            .arg(licence::kMinPassphraseLength),
        QLineEdit::Password, QString(), &ok);
    if (!ok)
        return;
    const QString again = QInputDialog::getText(this, T("keygen.choose_passphrase"), T("keygen.type_passphrase_again"),
                                                QLineEdit::Password, QString(), &ok);
    if (!ok)
        return;
    if (passphrase != again) {
        showError(T("keygen.two_passphrases_are_different_nothing"));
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
    showError(T("keygen.key_pair_created_put_line"));
}

void KeygenWindow::openKeyFile()
{
    const QString path = QFileDialog::getOpenFileName(this, T("keygen.open_vendor_key_file"), m_keyFilePath,
                                                      T("keygen.vendor_key_files_key_all"));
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
        showError(T("keygen.open_your_key_file_first"));
        return false;
    }
    bool ok = false;
    const QString passphrase = QInputDialog::getText(this, T("keygen.unlock_key_file"), T("keygen.passphrase_for_key_file"),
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
            showError(T("keygen.that_isn_t_valid_reset"));
            return;
        }
        if (!m_identityChecked->isChecked()) {
            showError(T("keygen.reset_code_lets_whoever_has"));
            return;
        }
    } else {
        machineCode = MachineCode::parse(m_code->text());
        if (machineCode.isEmpty()) {
            showError(T("keygen.that_isn_t_valid_machine"));
            return;
        }
    }
    if (note.isEmpty()) {
        showError(T("keygen.enter_note_for_log_such"));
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
    showError(reset ? T("keygen.reset_code_issued_for_machine").arg(MachineCode::format(machineCode))
                    : T("keygen.licence_key_issued_for_machine").arg(MachineCode::format(machineCode)));
}

void KeygenWindow::copyResult()
{
    QApplication::clipboard()->setText(m_result->toPlainText());
}

void KeygenWindow::saveResult()
{
    const bool reset = m_resetKind->isChecked();
    const QString path = QFileDialog::getSaveFileName(
        this, T("keygen.save"), reset ? QStringLiteral("reset_code.txt") : QStringLiteral("licence.key"),
        reset ? T("keygen.text_files_txt") : T("keygen.licence_keys_key"));
    if (path.isEmpty())
        return;
    try {
        licence::writeKeyFile(path, m_result->toPlainText());
    } catch (const Error &e) {
        showError(e.message());
    }
}

} // namespace rm
