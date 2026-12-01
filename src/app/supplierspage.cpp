#include "supplierspage.h"
#include "texts.h"

#include "clock.h"
#include "currencies.h"
#include "error.h"
#include "ingredients.h"
#include "pickers.h"
#include "services.h"
#include "suppliers.h"
#include "uihelpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTableView>
#include <QVBoxLayout>

namespace rm {

namespace {

QPlainTextEdit *textBox(const QString &text, int lines)
{
    QPlainTextEdit *edit = new QPlainTextEdit(text);
    edit->setTabChangesFocus(true);
    edit->setFixedHeight(edit->fontMetrics().lineSpacing() * lines + 12);
    return edit;
}

QDialogButtonBox *saveButtons(QDialog *dialog)
{
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setObjectName(QStringLiteral("save"));
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

} // namespace

// --- SupplierDialog ---

SupplierDialog::SupplierDialog(Services &services, qint64 id, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_id(id)
{
    ui::prepareDialog(this);
    setWindowTitle(id == 0 ? T("supplierspage.new_supplier") : T("supplierspage.edit_supplier"));
    Supplier s;
    if (id != 0)
        s = services.suppliers().get(id);
    else
        s.currency = services.currencies().home().code;

    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_name = new QLineEdit(s.name);
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setMaxLength(100);
    form->addRow(T("supplierspage.name"), m_name);
    m_contact = new QLineEdit(s.contact);
    m_contact->setObjectName(QStringLiteral("contact"));
    form->addRow(T("supplierspage.contact_person"), m_contact);
    m_phone = new QLineEdit(s.phone);
    m_phone->setObjectName(QStringLiteral("phone"));
    form->addRow(T("supplierspage.phone"), m_phone);
    m_email = new QLineEdit(s.email);
    m_email->setObjectName(QStringLiteral("email"));
    form->addRow(T("supplierspage.email"), m_email);
    m_address = textBox(s.address, 3);
    m_address->setObjectName(QStringLiteral("address"));
    form->addRow(T("supplierspage.address"), m_address);
    m_taxNumber = new QLineEdit(s.taxNumber);
    m_taxNumber->setObjectName(QStringLiteral("taxNumber"));
    form->addRow(T("supplierspage.tax_or_registration_number"), m_taxNumber);
    m_currency = new QComboBox;
    m_currency->setObjectName(QStringLiteral("currency"));
    ui::fillCurrencies(m_currency, services.currencies(), s.currency);
    form->addRow(T("supplierspage.currency_of_invoices"), m_currency);
    m_terms = new QSpinBox;
    m_terms->setObjectName(QStringLiteral("terms"));
    m_terms->setRange(0, 365);
    m_terms->setSuffix(T("supplierspage.days"));
    m_terms->setValue(s.paymentTerms);
    form->addRow(T("supplierspage.payment_terms"), m_terms);
    m_rating = new QComboBox;
    m_rating->setObjectName(QStringLiteral("rating"));
    m_rating->addItem(T("supplierspage.no_rating"), 0);
    for (int stars = 1; stars <= 5; ++stars)
        m_rating->addItem(T("supplierspage.of_5").arg(stars), stars);
    ui::selectData(m_rating, s.rating);
    form->addRow(T("supplierspage.quality_rating"), m_rating);
    m_notes = textBox(s.notes, 3);
    m_notes->setObjectName(QStringLiteral("notes"));
    form->addRow(T("supplierspage.notes"), m_notes);
    m_active = new QCheckBox(T("supplierspage.active"));
    m_active->setObjectName(QStringLiteral("active"));
    m_active->setChecked(s.active);
    form->addRow(QString(), m_active);
    layout->addLayout(form);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);
    QDialogButtonBox *buttons = saveButtons(this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SupplierDialog::save);
    layout->addWidget(buttons);
    resize(480, sizeHint().height());
}

void SupplierDialog::save()
{
    Supplier s;
    s.id = m_id;
    s.name = m_name->text();
    s.contact = m_contact->text();
    s.phone = m_phone->text();
    s.email = m_email->text();
    s.address = m_address->toPlainText();
    s.taxNumber = m_taxNumber->text();
    s.currency = m_currency->currentData().toString();
    s.paymentTerms = m_terms->value();
    s.rating = m_rating->currentData().toInt();
    s.notes = m_notes->toPlainText();
    s.active = m_active->isChecked();
    try {
        if (m_id == 0)
            m_id = m_services.suppliers().create(s);
        else
            m_services.suppliers().update(s);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

// --- SupplierItemDialog ---

SupplierItemDialog::SupplierItemDialog(Services &services, qint64 supplierId, qint64 itemId, QWidget *parent)
    : QDialog(parent)
    , m_services(services)
    , m_supplierId(supplierId)
    , m_itemId(itemId)
{
    ui::prepareDialog(this);
    const Supplier supplier = services.suppliers().get(supplierId);
    setWindowTitle(itemId == 0 ? T("supplierspage.new_item_from").arg(supplier.name) : T("supplierspage.edit_item_from").arg(supplier.name));
    SupplierItem item;
    if (itemId != 0)
        item = services.suppliers().item(itemId);

    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_ingredient = new QComboBox;
    m_ingredient->setObjectName(QStringLiteral("ingredient"));
    ui::fillIngredients(m_ingredient, services.ingredients(), item.ingredientId);
    form->addRow(T("supplierspage.ingredient"), m_ingredient);
    m_code = new QLineEdit(item.code);
    m_code->setObjectName(QStringLiteral("code"));
    form->addRow(T("supplierspage.supplier_s_code"), m_code);
    m_name = new QLineEdit(item.name);
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setPlaceholderText(T("supplierspage.supplier_s_name_for_it"));
    form->addRow(T("supplierspage.supplier_s_name"), m_name);
    m_pack = new QLineEdit(item.pack);
    m_pack->setObjectName(QStringLiteral("pack"));
    m_pack->setPlaceholderText(T("supplierspage.for_example_case_6_x"));
    form->addRow(T("supplierspage.pack"), m_pack);
    m_packSize = new QLineEdit;
    m_packSize->setObjectName(QStringLiteral("packSize"));
    m_packUnit = ui::plainLabel();
    QHBoxLayout *sizeRow = new QHBoxLayout;
    sizeRow->addWidget(m_packSize, 1);
    sizeRow->addWidget(m_packUnit);
    form->addRow(T("supplierspage.one_pack_holds"), sizeRow);
    m_hasPrice = new QCheckBox(T("supplierspage.quoted_price_per_pack"));
    m_hasPrice->setObjectName(QStringLiteral("hasPrice"));
    m_price = new QLineEdit;
    m_price->setObjectName(QStringLiteral("price"));
    m_currency = new QComboBox;
    m_currency->setObjectName(QStringLiteral("currency"));
    ui::fillCurrencies(m_currency, services.currencies(), item.hasPrice ? item.lastCurrency : supplier.currency);
    QHBoxLayout *priceRow = new QHBoxLayout;
    priceRow->addWidget(m_price, 1);
    priceRow->addWidget(m_currency);
    form->addRow(m_hasPrice, priceRow);
    m_active = new QCheckBox(T("supplierspage.active"));
    m_active->setObjectName(QStringLiteral("active"));
    m_active->setChecked(item.active);
    form->addRow(QString(), m_active);
    layout->addLayout(form);
    QLabel *help = ui::hintLabel(T("supplierspage.deliveries_keep_last_price_up"));
    help->setWordWrap(true);
    layout->addWidget(help);
    m_message = ui::messageLabel();
    layout->addWidget(m_message);
    QDialogButtonBox *buttons = saveButtons(this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SupplierItemDialog::save);
    layout->addWidget(buttons);

    if (item.hasPrice) {
        m_hasPrice->setChecked(true);
        m_price->setText(formatAmount(item.lastPrice, services.currencies().find(item.lastCurrency)));
    }
    ingredientChanged();
    if (itemId != 0)
        m_packSize->setText(formatQuantity(item.packSize, item.unit, false));
    connect(m_ingredient, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &SupplierItemDialog::ingredientChanged);
    resize(460, sizeHint().height());
}

void SupplierItemDialog::ingredientChanged()
{
    const qint64 id = m_ingredient->currentData().toLongLong();
    if (id == 0) {
        m_packUnit->clear();
        return;
    }
    try {
        m_packUnit->setText(m_services.ingredients().get(id).unit().symbol);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
}

void SupplierItemDialog::save()
{
    SupplierItem item;
    try {
        if (m_itemId != 0)
            item = m_services.suppliers().item(m_itemId);
        item.supplierId = m_supplierId;
        item.ingredientId = m_ingredient->currentData().toLongLong();
        if (item.ingredientId == 0) {
            ui::setMessage(m_message, T("supplierspage.choose_ingredient_add_it_on"));
            return;
        }
        const Ingredient ingredient = m_services.ingredients().get(item.ingredientId);
        if (!parseQuantity(m_packSize->text(), ingredient.baseUnit, ingredient.unit(), &item.packSize)
            || item.packSize <= 0) {
            ui::setMessage(m_message, T("supplierspage.enter_how_much_one_pack")
                                          .arg(ingredient.unit().symbol));
            return;
        }
        item.code = m_code->text();
        item.name = m_name->text();
        item.pack = m_pack->text();
        item.active = m_active->isChecked();
        item.hasPrice = m_hasPrice->isChecked();
        if (item.hasPrice) {
            item.lastCurrency = m_currency->currentData().toString();
            if (!parseMoney(m_price->text(), m_services.currencies().find(item.lastCurrency), &item.lastPrice)) {
                ui::setMessage(m_message, T("supplierspage.enter_quoted_price_as_amount").arg(item.lastCurrency));
                return;
            }
        }
        if (m_itemId == 0)
            m_itemId = m_services.suppliers().addItem(item);
        else
            m_services.suppliers().updateItem(item);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
        return;
    }
    accept();
}

// --- SuppliersTab ---

SuppliersTab::SuppliersTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("suppliersTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);

    m_showInactive = new QCheckBox(T("supplierspage.show_inactive"));
    m_showInactive->setObjectName(QStringLiteral("showInactive"));
    layout->addWidget(m_showInactive);
    m_suppliers = ui::tableView();
    m_suppliers->setObjectName(QStringLiteral("suppliersTable"));
    m_supplierModel = new QStandardItemModel(this);
    m_supplierModel->setHorizontalHeaderLabels(QStringList() << T("supplierspage.name_2") << T("supplierspage.contact") << T("supplierspage.phone_2")
                                                             << T("supplierspage.currency") << T("supplierspage.terms") << T("supplierspage.rating")
                                                             << T("supplierspage.tier") << T("supplierspage.status"));
    m_suppliers->setModel(m_supplierModel);
    layout->addWidget(m_suppliers, 2);

    QHBoxLayout *supplierButtons = new QHBoxLayout;
    QPushButton *add = new QPushButton(T("supplierspage.new_supplier_2"));
    add->setObjectName(QStringLiteral("newSupplier"));
    QPushButton *edit = new QPushButton(T("supplierspage.edit"));
    edit->setObjectName(QStringLiteral("editSupplier"));
    m_toggleSupplier = new QPushButton(T("supplierspage.deactivate"));
    m_toggleSupplier->setObjectName(QStringLiteral("toggleSupplier"));
    QPushButton *remove = new QPushButton(T("supplierspage.delete"));
    remove->setObjectName(QStringLiteral("deleteSupplier"));
    supplierButtons->addWidget(add);
    supplierButtons->addWidget(edit);
    supplierButtons->addWidget(m_toggleSupplier);
    supplierButtons->addWidget(remove);
    supplierButtons->addStretch(1);
    layout->addLayout(supplierButtons);

    QGroupBox *catalogue = new QGroupBox(T("supplierspage.catalogue"));
    QVBoxLayout *catalogueLayout = new QVBoxLayout(catalogue);
    m_catalogueTitle = ui::plainLabel();
    catalogueLayout->addWidget(m_catalogueTitle);
    m_items = ui::tableView();
    m_items->setObjectName(QStringLiteral("itemsTable"));
    m_itemModel = new QStandardItemModel(this);
    m_itemModel->setHorizontalHeaderLabels(QStringList() << T("supplierspage.item") << T("supplierspage.ingredient_2") << T("supplierspage.pack_holds")
                                                         << T("supplierspage.last_price") << T("supplierspage.per_unit") << T("supplierspage.since")
                                                         << T("supplierspage.status"));
    m_items->setModel(m_itemModel);
    catalogueLayout->addWidget(m_items);
    QHBoxLayout *itemButtons = new QHBoxLayout;
    QPushButton *addItem = new QPushButton(T("supplierspage.add_item"));
    addItem->setObjectName(QStringLiteral("addItem"));
    QPushButton *editItem = new QPushButton(T("supplierspage.edit_item"));
    editItem->setObjectName(QStringLiteral("editItem"));
    m_toggleItem = new QPushButton(T("supplierspage.deactivate_item"));
    m_toggleItem->setObjectName(QStringLiteral("toggleItem"));
    QPushButton *removeItem = new QPushButton(T("supplierspage.delete_item"));
    removeItem->setObjectName(QStringLiteral("deleteItem"));
    itemButtons->addWidget(addItem);
    itemButtons->addWidget(editItem);
    itemButtons->addWidget(m_toggleItem);
    itemButtons->addWidget(removeItem);
    itemButtons->addStretch(1);
    catalogueLayout->addLayout(itemButtons);
    layout->addWidget(catalogue, 3);

    m_message = ui::messageLabel();
    layout->addWidget(m_message);

    connect(m_showInactive, &QCheckBox::toggled, this, &SuppliersTab::refresh);
    connect(m_suppliers->selectionModel(), &QItemSelectionModel::selectionChanged, this, &SuppliersTab::showCatalogue);
    connect(m_suppliers, &QTableView::activated, this, &SuppliersTab::editSupplier);
    connect(add, &QPushButton::clicked, this, &SuppliersTab::newSupplier);
    connect(edit, &QPushButton::clicked, this, &SuppliersTab::editSupplier);
    connect(m_toggleSupplier, &QPushButton::clicked, this, &SuppliersTab::toggleSupplier);
    connect(remove, &QPushButton::clicked, this, &SuppliersTab::deleteSupplier);
    connect(m_items, &QTableView::activated, this, &SuppliersTab::editItem);
    connect(addItem, &QPushButton::clicked, this, &SuppliersTab::addItem);
    connect(editItem, &QPushButton::clicked, this, &SuppliersTab::editItem);
    connect(m_toggleItem, &QPushButton::clicked, this, &SuppliersTab::toggleItem);
    connect(removeItem, &QPushButton::clicked, this, &SuppliersTab::deleteItem);
    refresh();
}

void SuppliersTab::refresh()
{
    const qint64 keep = ui::selectedId(m_suppliers);
    m_supplierModel->removeRows(0, m_supplierModel->rowCount());
    try {
        const QMap<qint64, QString> tiers = m_services.reports().supplierTiers();
        for (const Supplier &s : m_services.suppliers().list(m_showInactive->isChecked())) {
            m_supplierModel->appendRow(QList<QStandardItem *>()
                                       << ui::cell(s.name, false, s.id) << ui::cell(s.contact) << ui::cell(s.phone)
                                       << ui::cell(s.currency) << ui::cell(T("supplierspage.days_2").arg(s.paymentTerms), true)
                                       << ui::cell(s.rating > 0 ? T("supplierspage.of_5").arg(s.rating) : QString())
                                       << ui::cell(tiers.value(s.id))
                                       << ui::cell(s.active ? QString() : T("supplierspage.inactive")));
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_suppliers->resizeColumnsToContents();
    if (!ui::selectId(m_suppliers, keep) && m_supplierModel->rowCount() > 0)
        m_suppliers->selectRow(0);
    showCatalogue();
}

void SuppliersTab::showCatalogue()
{
    const qint64 keep = ui::selectedId(m_items);
    m_itemModel->removeRows(0, m_itemModel->rowCount());
    const qint64 supplierId = ui::selectedId(m_suppliers);
    if (supplierId == 0) {
        m_catalogueTitle->setText(T("supplierspage.choose_supplier_to_see_what"));
        return;
    }
    try {
        const Supplier supplier = m_services.suppliers().get(supplierId);
        m_toggleSupplier->setText(supplier.active ? T("supplierspage.deactivate") : T("supplierspage.activate"));
        m_catalogueTitle->setText(T("supplierspage.what_sells").arg(supplier.name));
        const Currency home = m_services.currencies().home();
        for (const SupplierItem &item : m_services.suppliers().items(supplierId, true)) {
            const Currency currency = m_services.currencies().find(item.lastCurrency);
            m_itemModel->appendRow(
                QList<QStandardItem *>()
                << ui::cell(item.description(), false, item.id) << ui::cell(item.ingredientName)
                << ui::cell(formatQuantity(item.packSize, item.unit), true)
                << ui::cell(item.hasPrice ? ui::moneyPair(currency, item.lastPrice, home, item.lastPriceHome) : QString(),
                            true)
                << ui::cell(item.hasPrice ? T("supplierspage.per").arg(m_services.currencies().both(item.homePricePerUnit()), item.unit.symbol)
                                          : QString(),
                            true)
                << ui::cell(item.hasPrice ? toDateText(item.lastPriceDate) : QString())
                << ui::cell(item.active ? QString() : T("supplierspage.inactive")));
        }
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    m_items->resizeColumnsToContents();
    ui::selectId(m_items, keep);
}

void SuppliersTab::newSupplier()
{
    SupplierDialog dialog(m_services, 0, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    refresh();
    ui::selectId(m_suppliers, dialog.supplierId());
}

void SuppliersTab::editSupplier()
{
    const qint64 id = ui::selectedId(m_suppliers);
    if (id == 0)
        return;
    SupplierDialog dialog(m_services, id, this);
    if (dialog.exec() == QDialog::Accepted)
        refresh();
}

void SuppliersTab::toggleSupplier()
{
    const qint64 id = ui::selectedId(m_suppliers);
    if (id == 0)
        return;
    try {
        const Supplier s = m_services.suppliers().get(id);
        m_services.suppliers().setActive(id, !s.active);
        ui::setMessage(m_message, s.active ? T("supplierspage.deactivated_its_history_is_kept").arg(s.name)
                                           : T("supplierspage.activated").arg(s.name),
                       false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

void SuppliersTab::deleteSupplier()
{
    const qint64 id = ui::selectedId(m_suppliers);
    if (id == 0)
        return;
    try {
        const Supplier s = m_services.suppliers().get(id);
        if (m_services.suppliers().isUsed(id)) {
            ui::setMessage(m_message, T("supplierspage.has_been_used_so_it").arg(s.name));
            return;
        }
        if (!ui::confirm(this, T("supplierspage.delete_2").arg(s.name)))
            return;
        m_services.suppliers().remove(id);
        ui::setMessage(m_message, T("supplierspage.deleted").arg(s.name), false);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    refresh();
}

void SuppliersTab::addItem()
{
    const qint64 supplierId = ui::selectedId(m_suppliers);
    if (supplierId == 0)
        return;
    SupplierItemDialog dialog(m_services, supplierId, 0, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    showCatalogue();
    ui::selectId(m_items, dialog.itemId());
}

void SuppliersTab::editItem()
{
    const qint64 supplierId = ui::selectedId(m_suppliers);
    const qint64 itemId = ui::selectedId(m_items);
    if (supplierId == 0 || itemId == 0)
        return;
    SupplierItemDialog dialog(m_services, supplierId, itemId, this);
    if (dialog.exec() == QDialog::Accepted)
        showCatalogue();
}

void SuppliersTab::toggleItem()
{
    const qint64 itemId = ui::selectedId(m_items);
    if (itemId == 0)
        return;
    try {
        const SupplierItem item = m_services.suppliers().item(itemId);
        m_services.suppliers().setItemActive(itemId, !item.active);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    showCatalogue();
}

void SuppliersTab::deleteItem()
{
    const qint64 itemId = ui::selectedId(m_items);
    if (itemId == 0)
        return;
    try {
        const SupplierItem item = m_services.suppliers().item(itemId);
        if (m_services.suppliers().isItemUsed(itemId)) {
            ui::setMessage(m_message, T("supplierspage.this_item_has_been_ordered"));
            return;
        }
        if (!ui::confirm(this, T("supplierspage.delete_from_catalogue").arg(item.description())))
            return;
        m_services.suppliers().removeItem(itemId);
    } catch (const Error &e) {
        ui::setMessage(m_message, e.message());
    }
    showCatalogue();
}

// --- PriceComparisonTab ---

PriceComparisonTab::PriceComparisonTab(Services &services, QWidget *parent)
    : QWidget(parent)
    , m_services(services)
{
    setObjectName(QStringLiteral("priceComparisonTab"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    QFormLayout *form = new QFormLayout;
    m_ingredient = new QComboBox;
    m_ingredient->setObjectName(QStringLiteral("ingredient"));
    form->addRow(T("supplierspage.ingredient"), m_ingredient);
    layout->addLayout(form);
    m_table = ui::tableView();
    m_table->setObjectName(QStringLiteral("comparisonTable"));
    m_model = new QStandardItemModel(this);
    m_model->setHorizontalHeaderLabels(QStringList() << T("supplierspage.supplier") << T("supplierspage.item") << T("supplierspage.pack_holds")
                                                     << T("supplierspage.last_price") << T("supplierspage.per_unit_home_currency")
                                                     << T("supplierspage.since"));
    m_table->setModel(m_model);
    layout->addWidget(m_table, 1);
    m_summary = ui::plainLabel();
    m_summary->setObjectName(QStringLiteral("summary"));
    m_summary->setWordWrap(true);
    layout->addWidget(m_summary);
    connect(m_ingredient, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
            &PriceComparisonTab::showPrices);
    refresh();
}

void PriceComparisonTab::refresh()
{
    try {
        ui::fillIngredients(m_ingredient, m_services.ingredients(), m_ingredient->currentData().toLongLong());
    } catch (const Error &e) {
        m_summary->setText(e.message());
    }
    showPrices();
}

void PriceComparisonTab::showPrices()
{
    m_model->removeRows(0, m_model->rowCount());
    const qint64 id = m_ingredient->currentData().toLongLong();
    if (id == 0) {
        m_summary->setText(T("supplierspage.add_ingredients_and_supplier_catalogues"));
        return;
    }
    try {
        const Currency home = m_services.currencies().home();
        const QList<SupplierItem> items = m_services.suppliers().compare(id);
        for (const SupplierItem &item : items) {
            const Currency currency = m_services.currencies().find(item.lastCurrency);
            m_model->appendRow(QList<QStandardItem *>()
                               << ui::cell(item.supplierName, false, item.id) << ui::cell(item.description())
                               << ui::cell(formatQuantity(item.packSize, item.unit), true)
                               << ui::cell(ui::moneyPair(currency, item.lastPrice, home, item.lastPriceHome), true)
                               << ui::cell(T("supplierspage.per").arg(m_services.currencies().both(item.homePricePerUnit()), item.unit.symbol),
                                           true)
                               << ui::cell(toDateText(item.lastPriceDate)));
        }
        m_summary->setText(items.isEmpty() ? T("supplierspage.no_supplier_has_price_for")
                                           : T("supplierspage.cheapest_first_at_exchange_rate"));
    } catch (const Error &e) {
        m_summary->setText(e.message());
    }
    m_table->resizeColumnsToContents();
}

// --- SuppliersPage ---

SuppliersPage::SuppliersPage(Services &services, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("suppliersPage"));
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addWidget(ui::headingLabel(T("supplierspage.suppliers")));
    m_tabs = new QTabWidget;
    m_tabs->setObjectName(QStringLiteral("suppliersTabs"));
    m_tabs->addTab(new SuppliersTab(services), T("supplierspage.suppliers_and_catalogues"));
    m_tabs->addTab(new PriceComparisonTab(services), T("supplierspage.price_comparison"));
    layout->addWidget(m_tabs, 1);
    connect(m_tabs, &QTabWidget::currentChanged, this, &SuppliersPage::refreshCurrent);
}

void SuppliersPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refreshCurrent();
}

void SuppliersPage::refreshCurrent()
{
    if (QWidget *tab = m_tabs->currentWidget())
        QMetaObject::invokeMethod(tab, "refresh");
}

} // namespace rm
