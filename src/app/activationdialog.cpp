#include "activationdialog.h"
#include "texts.h"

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
    setWindowTitle(T("activationdialog.activate_restaurant_manager"));

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->addWidget(ui::brandBanner());
    layout->addWidget(ui::headingLabel(T("activationdialog.this_pc_needs_licence_key")));

    QLabel *intro = ui::plainLabel(T("activationdialog.send_machine_code_below_to"));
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
        ui::setMessage(buildLabel, T("activationdialog.this_copy_of_restaurant_manager"));
        layout->addWidget(buildLabel);
    }

    QFormLayout *form = new QFormLayout;
    m_codeEdit = new QLineEdit(MachineCode::format(machineCode));
    m_codeEdit->setObjectName(QStringLiteral("machineCode"));
    m_codeEdit->setReadOnly(true);
    m_codeEdit->setFont(ui::codeFont());
    QPushButton *copyButton = new QPushButton(T("activationdialog.copy"));
    QHBoxLayout *codeRow = new QHBoxLayout;
    codeRow->addWidget(m_codeEdit, 1);
    codeRow->addWidget(copyButton);
    form->addRow(T("activationdialog.machine_code"), codeRow);

    m_keyEdit = new QPlainTextEdit;
    m_keyEdit->setObjectName(QStringLiteral("licenceKey"));
    m_keyEdit->setFont(ui::codeFont());
    m_keyEdit->setTabChangesFocus(true);
    m_keyEdit->setFixedHeight(m_keyEdit->fontMetrics().lineSpacing() * 4 + 12);
    form->addRow(T("activationdialog.licence_key"), m_keyEdit);
    layout->addLayout(form);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    QDialogButtonBox *buttons = new QDialogButtonBox;
    QPushButton *loadButton = buttons->addButton(T("activationdialog.load_from_file"), QDialogButtonBox::ActionRole);
    QPushButton *activateButton = buttons->addButton(T("activationdialog.activate"), QDialogButtonBox::AcceptRole);
    activateButton->setObjectName(QStringLiteral("activate"));
    activateButton->setDefault(true);
    buttons->addButton(T("activationdialog.quit"), QDialogButtonBox::RejectRole);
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
    const QString path = QFileDialog::getOpenFileName(this, T("activationdialog.load_licence_key"), QString(),
                                                      T("activationdialog.licence_keys_key_txt_all"));
    if (path.isEmpty())
        return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        ui::setMessage(m_message, T("activationdialog.file_can_t_be_opened").arg(file.errorString()));
        return;
    }
    m_keyEdit->setPlainText(QString::fromUtf8(file.read(4096)).trimmed());
    ui::setMessage(m_message, QString());
}

void ActivationDialog::activate()
{
    if (m_publicKey.isEmpty()) {
        ui::setMessage(m_message, T("activationdialog.this_copy_of_restaurant_manager_2"));
        return;
    }
    const QString key = licence::normaliseSignature(m_keyEdit->toPlainText());
    if (key.isEmpty()) {
        ui::setMessage(m_message, T("activationdialog.that_isn_t_complete_licence")
                                      .arg(licence::kSignatureLength));
        return;
    }
    if (!licence::verifyLicenceKey(key, m_machineCode, m_publicKey)) {
        ui::setMessage(m_message, T("activationdialog.this_key_isn_t_valid")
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
