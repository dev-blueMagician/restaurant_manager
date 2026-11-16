#ifndef RM_INGREDIENTSTAB_H
#define RM_INGREDIENTSTAB_H

#include "units.h"

#include <QDialog>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QStandardItemModel;
class QTableView;

namespace rm {

class Services;

// Adds or edits an ingredient (FR-I1).
class IngredientDialog : public QDialog
{
    Q_OBJECT

public:
    // id 0 adds a new ingredient.
    IngredientDialog(Services &services, qint64 id, QWidget *parent = nullptr);

    qint64 ingredientId() const { return m_id; }

private slots:
    void baseUnitChanged();
    void displayUnitChanged();
    void save();

private:
    void fillUnits(BaseUnit base, const QString &select);
    BaseUnit currentBase() const;
    Unit currentUnit() const;

    Services &m_services;
    qint64 m_id;
    Unit m_unit; // the display unit the reorder amounts are written in
    QLineEdit *m_name;
    QComboBox *m_category;
    QComboBox *m_location;
    QComboBox *m_supplier;
    QComboBox *m_baseUnit;
    QComboBox *m_displayUnit;
    QLineEdit *m_reorderLevel;
    QLineEdit *m_reorderQuantity;
    QLabel *m_levelUnit;
    QLabel *m_quantityUnit;
    QPlainTextEdit *m_notes;
    QCheckBox *m_active;
    QLabel *m_message;
};

// Stock > Ingredients: the ingredient list with what is on hand and its value.
class IngredientsTab : public QWidget
{
    Q_OBJECT

public:
    explicit IngredientsTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void newIngredient();
    void editIngredient();
    void toggleActive();
    void deleteIngredient();
    void updateButtons();

private:
    void fillFilters();

    Services &m_services;
    QLineEdit *m_search;
    QComboBox *m_category;
    QComboBox *m_location;
    QCheckBox *m_showInactive;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QPushButton *m_edit;
    QPushButton *m_toggle;
    QPushButton *m_delete;
    QLabel *m_summary;
    QLabel *m_message;
};

} // namespace rm

#endif
