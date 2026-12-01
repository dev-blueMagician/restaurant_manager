#include "movementstab.h"
#include "texts.h"

#include "clock.h"
#include "currencies.h"
#include "error.h"
#include "ingredients.h"
#include "services.h"
#include "uihelpers.h"

#include <QComboBox>
#include <QDateEdit>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {

namespace {

const int kShownRows = 1000;

} // namespace

MovementsTab::MovementsTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("movementsTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);

    QHBoxLayout *filters = new QHBoxLayout;
    m_ingredient = new QComboBox;
    m_ingredient->setObjectName(QStringLiteral("ingredientFilter"));
    m_kind = new QComboBox;
    m_kind->setObjectName(QStringLiteral("kindFilter"));
    m_kind->addItem(T("movementstab.all_types"), -1);
    for (int k = int(MovementKind::Opening); k <= int(MovementKind::Count); ++k)
        m_kind->addItem(movementKindName(MovementKind(k)), k);
    const QDate today = localToday(services.clock());
    m_from = ui::dateEdit(today.addDays(-30));
    m_from->setObjectName(QStringLiteral("from"));
    m_to = ui::dateEdit(today);
    m_to->setObjectName(QStringLiteral("to"));
    QLabel *fromLabel = new QLabel(T("movementstab.from"));
    fromLabel->setBuddy(m_from);
    QLabel *toLabel = new QLabel(T("movementstab.to"));
    toLabel->setBuddy(m_to);
    QPushButton *exportButton = new QPushButton(T("movementstab.export_csv"));
    exportButton->setObjectName(QStringLiteral("exportCsv"));
    filters->addWidget(m_ingredient, 2);
    filters->addWidget(m_kind, 1);
    filters->addWidget(fromLabel);
    filters->addWidget(m_from);
    filters->addWidget(toLabel);
    filters->addWidget(m_to);
    filters->addWidget(exportButton);
    layout->addLayout(filters);

    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("movementsTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("movementstab.date") << T("movementstab.ingredient") << T("movementstab.type") << T("movementstab.quantity")
                                                     << T("movementstab.value") << T("movementstab.reason") << T("movementstab.note"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    layout->addWidget(m_summary);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_ingredient, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &MovementsTab::refresh);
    connect(m_kind, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &MovementsTab::refresh);
    connect(m_from, &QDateEdit::dateChanged, this, &MovementsTab::refresh);
    connect(m_to, &QDateEdit::dateChanged, this, &MovementsTab::refresh);
    connect(exportButton, &QPushButton::clicked, this, &MovementsTab::exportCsv);
    refresh();
}

void MovementsTab::fillIngredients()
{
    const qint64 keep = m_ingredient->count() ? m_ingredient->currentData().toLongLong() : 0;
    const QSignalBlocker blocker(m_ingredient);
    m_ingredient->clear();
    m_ingredient->addItem(T("movementstab.all_ingredients"), qint64(0));
    IngredientFilter all;
    all.includeInactive = true;
    for (const Ingredient &i : m_services.ingredients().list(all))
        m_ingredient->addItem(i.active ? i.name : T("movementstab.inactive").arg(i.name), i.id);
    ui::selectData(m_ingredient, keep);
}

MovementFilter MovementsTab::filter() const
{
    MovementFilter f;
    f.ingredientId = m_ingredient->currentData().toLongLong();
    f.from = m_from->date();
    f.to = m_to->date();
    const int kind = m_kind->currentData().toInt();
    if (kind >= 0)
        f.kinds << MovementKind(kind);
    return f;
}

void MovementsTab::refresh()
{
    m_model->removeRows(0, m_model->rowCount());
    try {
        fillIngredients();
        const Currency home = m_services.currencies().home();
        MovementFilter f = filter();
        f.limit = kShownRows + 1;
        const QList<Movement> rows = m_services.stock().movements(f);
        qint64 total = 0;
        for (int r = 0; r < rows.size() && r < kShownRows; ++r) {
            const Movement &m = rows.at(r);
            QString note = m.note;
            if (m.reversedById)
                note = note.isEmpty() ? T("movementstab.reversed") : T("movementstab.reversed_2").arg(note);
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(toDateText(m.date), false, m.id) << ui::cell(m.ingredientName)
                               << ui::cell(movementKindName(m.kind))
                               << ui::cell(formatQuantity(m.quantity, m.unit), true)
                               << ui::cell(m_services.currencies().both(m.value, m.date), true) << ui::cell(m.reasonName) << ui::cell(note));
            total += m.value;
        }
        if (rows.size() > kShownRows)
            m_summary->setText(T("movementstab.showing_newest_movements_choose_shorter")
                                   .arg(kShownRows));
        else
            m_summary->setText(T("movementstab.movements_net_value").arg(rows.size()).arg(m_services.currencies().both(total)));
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_table->resizeColumnsToContents();
}

bool MovementsTab::exportTo(const QString &path, QString *error) const
{
    try {
        const QString csv = m_services.stock().movementsCsv(filter(), m_services.currencies().home().decimals);
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) {
            *error = file.errorString();
            return false;
        }
        file.write("\xEF\xBB\xBF"); // so spreadsheet programs read names in any language
        file.write(csv.toUtf8());
        if (!file.commit()) {
            *error = file.errorString();
            return false;
        }
    } catch (const Error &e) {
        *error = e.message();
        return false;
    }
    return true;
}

void MovementsTab::exportCsv()
{
    const QString name = T("movementstab.stock_movements_to_csv").arg(toDateText(m_from->date()), toDateText(m_to->date()));
    const QString path = QFileDialog::getSaveFileName(this, T("movementstab.export_movements"), QDir::home().filePath(name),
                                                      T("movementstab.csv_files_csv"));
    if (path.isEmpty())
        return;
    QString error;
    if (exportTo(path, &error))
        ui::setMessage(m_message, T("movementstab.saved").arg(QDir::toNativeSeparators(path)), false);
    else
        ui::setMessage(m_message, T("movementstab.file_can_t_be_saved").arg(error));
}

} // namespace rm
