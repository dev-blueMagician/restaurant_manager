#include "activationdialog.h"

#include "audit.h"
#include "error.h"
#include "licence/licence.h"
#include "licence/machinecode.h"
#include "services.h"
#include "uihelpers.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace rm {

ActivationDialog::ActivationDialog(Services &services, const QString &machineCode, const QByteArray &publicKey,
                                   const QString &problem, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_machineCode(machineCode)
    , m_publicKey(publicKey)
{
    ui::prepareDialog(this);
    setWindowTitle(tr("Activate Restaurant Manager"));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(ui::headingLabel(tr("This PC needs a licence key")));

    QLabel *intro = ui::plainLabel(tr("Send the machine code below to your vendor by email or chat. They will send "
                                      "back a licence key. Paste it here, or load the file they sent, and click "
                                      "Activate."));
    intro->setWordWrap(true);
    layout->addWidget(intro);

    if (!problem.isEmpty()) {
        QLabel *problemLabel = ui::messageLabel();
        problemLabel->setObjectName(QStringLiteral("problem"));
        ui::setMessage(problemLabel, problem);
        layout->addWidget(problemLabel);
    }
    if (publicKey.isEmpty()) {
        QLabel *buildLabel = ui::messageLabel();
        buildLabel->setObjectName(QStringLiteral("buildProblem"));
        ui::setMessage(buildLabel, tr("This copy of Restaurant Manager was built without the vendor's public key, so "
                                      "no licence key can activate it. Ask your vendor for a complete copy."));
        layout->addWidget(buildLabel);
    }

    QFormLayout *form = new QFormLayout;
    m_codeEdit = new QLineEdit(MachineCode::format(machineCode));
    m_codeEdit->setObjectName(QStringLiteral("machineCode"));
    m_codeEdit->setReadOnly(true);
    m_codeEdit->setFont(ui::codeFont());
    QPushButton *copyButton = new QPushButton(tr("&Copy"));
    QHBoxLayout *codeRow = new QHBoxLayout;
    codeRow->addWidget(m_codeEdit, 1);
    codeRow->addWidget(copyButton);
    form->addRow(tr("Machine code:"), codeRow);

    m_keyEdit = new QPlainTextEdit;
    m_keyEdit->setObjectName(QStringLiteral("licenceKey"));
    m_keyEdit->setFont(ui::codeFont());
    m_keyEdit->setTabChangesFocus(true);
    m_keyEdit->setFixedHeight(m_keyEdit->fontMetrics().lineSpacing() * 4 + 12);
    form->addRow(tr("Licence &key:"), m_keyEdit);
    layout->addLayout(form);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    QPushButton *loadButton = buttons->addButton(tr("&Load from file..."), QDialogButtonBox::ActionRole);
    QPushButton *activateButton = buttons->addButton(tr("&Activate"), QDialogButtonBox::AcceptRole);
    activateButton->setObjectName(QStringLiteral("activate"));
    activateButton->setDefault(true);
    buttons->addButton(tr("&Quit"), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);

    connect(copyButton, &QPushButton::clicked, this, &ActivationDialog::copyMachineCode);
    connect(loadButton, &QPushButton::clicked, this, &ActivationDialog::loadFromFile);
    connect(buttons, &QDialogButtonBox::accepted, this, &ActivationDialog::activate);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    m_keyEdit->setFocus();
    resize(640, sizeHint().height());
}

void ActivationDialog::copyMachineCode()
{
    QApplication::clipboard()->setText(MachineCode::format(m_machineCode));
}

void ActivationDialog::loadFromFile()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Load licence key"), QString(),
                                                      tr("Licence keys (*.key *.txt);;All files (*)"));
    if (path.isEmpty())
        return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        ui::setMessage(m_message, tr("The file can't be opened: %1").arg(file.errorString()));
        return;
    }
    m_keyEdit->setPlainText(QString::fromUtf8(file.read(4096)).trimmed());
    ui::setMessage(m_message, QString());
}

void ActivationDialog::activate()
{
    if (m_publicKey.isEmpty()) {
        ui::setMessage(m_message, tr("This copy of Restaurant Manager can't be activated, because it was built "
                                     "without the vendor's public key."));
        return;
    }
    const QString key = licence::normaliseSignature(m_keyEdit->toPlainText());
    if (key.isEmpty()) {
        ui::setMessage(m_message, tr("That isn't a complete licence key. A key has %1 letters and digits. Check that "
                                     "you copied all of it.")
                                      .arg(licence::kSignatureLength));
        return;
    }
    if (!licence::verifyLicenceKey(key, m_machineCode, m_publicKey)) {
        ui::setMessage(m_message, tr("This key isn't valid for this PC. Check that your vendor made it for machine "
                                     "code %1.")
                                      .arg(MachineCode::format(m_machineCode)));
        return;
    }
    try {
        licence::writeKeyFile(m_services.licenceKeyPath(), key);
        m_services.audit().record(audit::Activated);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

} // namespace rm
