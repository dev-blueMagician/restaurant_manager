#ifndef RM_RECIPEEDITOR_H
#define RM_RECIPEEDITOR_H

#include "menu.h"

#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QTableWidget;

namespace rm {

class Services;

// Edits the lines of a recipe (FR-R2, FR-R3): ingredients and prep recipes, each with a quantity in any unit that
// fits and a yield.
class RecipeEditor : public QWidget
{
    Q_OBJECT

public:
    // ownPrepId is the prep recipe being edited, which can't be one of its own components.
    RecipeEditor(Services &services, qint64 ownPrepId = 0, QWidget *parent = nullptr);

    void setLines(const QList<RecipeLine> &lines);
    // Reads the lines back. Returns false and sets *error if a quantity or yield isn't valid.
    bool lines(QList<RecipeLine> *out, QString *error) const;

    // For tests and the add row.
    void addLine(ComponentKind kind, qint64 componentId, const QString &quantity,
                 const QString &yield = QStringLiteral("100"));
    int lineCount() const;

signals:
    void changed();

private slots:
    void addClicked();
    void removeClicked();
    void componentPicked();

private:
    void fillComponents();
    void updateUsed(int row);

    Services &m_services;
    qint64 m_ownPrepId;
    bool m_loading;
    QTableWidget *m_table;
    QComboBox *m_component;
    QLineEdit *m_quantity;
    QLabel *m_unit;
    QLineEdit *m_yield;
};

} // namespace rm

#endif
