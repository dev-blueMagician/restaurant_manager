#ifndef RM_RECIPESPAGE_H
#define RM_RECIPESPAGE_H

#include <QDialog>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QStandardItemModel;
class QTabWidget;
class QTableView;

namespace rm {

class RecipeEditor;
class Services;

// Adds or edits a dish and its recipe (FR-R1, FR-R2), showing the cost as you edit (FR-R4).
class DishDialog : public QDialog
{
    Q_OBJECT

public:
    // id 0 adds a new dish.
    DishDialog(Services &services, qint64 id, QWidget *parent = nullptr);
    qint64 dishId() const { return m_id; }
    RecipeEditor *editor() const { return m_editor; }

public slots:
    void save();

private slots:
    void updateCosting();

private:
    Services &m_services;
    qint64 m_id;
    QLineEdit *m_name;
    QComboBox *m_category;
    QLineEdit *m_price;
    QLineEdit *m_priceB;
    QLineEdit *m_priceC; // in the second currency (FR-M2); null when there is none
    QPlainTextEdit *m_notes;
    QCheckBox *m_active;
    RecipeEditor *m_editor;
    QLabel *m_costing;
    QLabel *m_message;
};

// Adds or edits a prep recipe (FR-R3).
class PrepDialog : public QDialog
{
    Q_OBJECT

public:
    // id 0 adds a new prep recipe.
    PrepDialog(Services &services, qint64 id, QWidget *parent = nullptr);
    qint64 prepId() const { return m_id; }
    RecipeEditor *editor() const { return m_editor; }

public slots:
    void save();

private slots:
    void baseUnitChanged();
    void updateCosting();

private:
    bool readYield(qint64 *quantity) const;

    Services &m_services;
    qint64 m_id;
    QLineEdit *m_name;
    QComboBox *m_baseUnit;
    QLineEdit *m_yield;
    QComboBox *m_displayUnit;
    QPlainTextEdit *m_notes;
    QCheckBox *m_active;
    RecipeEditor *m_editor;
    QLabel *m_costing;
    QLabel *m_message;
};

// Recipes & menu > Dishes.
class DishesTab : public QWidget
{
    Q_OBJECT

public:
    explicit DishesTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void newDish();
    void editDish();
    void toggleDish();
    void deleteDish();
    void selectionChanged();

private:
    Services &m_services;
    QComboBox *m_category;
    QCheckBox *m_showInactive;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QLabel *m_summary;
    QPushButton *m_toggle;
    QLabel *m_message;
};

// Recipes & menu > Prep recipes.
class PrepsTab : public QWidget
{
    Q_OBJECT

public:
    explicit PrepsTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void newPrep();
    void editPrep();
    void togglePrep();
    void deletePrep();
    void selectionChanged();

private:
    Services &m_services;
    QCheckBox *m_showInactive;
    QTableView *m_table;
    QStandardItemModel *m_model;
    QPushButton *m_toggle;
    QLabel *m_message;
};

// Recipes & menu > Menu categories.
class MenuCategoriesTab : public QWidget
{
    Q_OBJECT

public:
    explicit MenuCategoriesTab(Services &services, QWidget *parent = nullptr);

public slots:
    void refresh();

private slots:
    void selectionChanged();
    void add();
    void rename();
    void moveUp();
    void moveDown();
    void toggleActive();
    void remove();

private:
    qint64 selectedId() const;
    void move(int delta);

    Services &m_services;
    QListWidget *m_items;
    QLineEdit *m_name;
    QPushButton *m_toggle;
    QLabel *m_message;
};

// The "Recipes & menu" page.
class RecipesPage : public QWidget
{
    Q_OBJECT

public:
    explicit RecipesPage(Services &services, QWidget *parent = nullptr);
    QTabWidget *tabs() const { return m_tabs; }

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void refreshCurrent();

private:
    QTabWidget *m_tabs;
};

} // namespace rm

#endif
