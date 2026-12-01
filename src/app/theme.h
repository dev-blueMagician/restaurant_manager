#ifndef RM_THEME_H
#define RM_THEME_H

#include <QColor>
#include <QFont>
#include <QIcon>
#include <QString>
#include <QStringList>

class QAbstractButton;
class QPixmap;
class QWidget;

// FR-T2: the fonts and colours of every screen, from theme.json. There are two font styles and three sizes; which
// screen element uses which is listed in docs/UI-DESIGN.md, section 2. The file is built into the program, and a
// theme.json beside the program replaces any value it gives. The look of each kind of widget is in style.qss, which
// uses the colours by name.

namespace rm {
namespace ui {

enum class FontStyle { Text, Heading };
enum class FontSize { Small, Normal, Large };

// Loads the built-in theme, then theme.json in `overrideFolder` if there is one. Returns problems found, for the log.
QStringList loadTheme(const QString &overrideFolder);

// The font for a style and size. Without loadTheme(), the built-in theme is used.
QFont themeFont(FontStyle style, FontSize size);

// A colour from "colors" in theme.json, such as "primary" or "danger". An unknown name gives the text colour.
QColor themeColor(const QString &name);
// The colour of a chart's series i, from "chart" in theme.json.
QColor chartColor(int i);
// style.qss with the colours filled in.
QString styleSheet();

// An icon from resources/icons drawn in a theme colour, with another for a list's selected item if given.
QIcon themeIcon(const QString &name, const QString &color = QStringLiteral("muted"),
                const QString &selectedColor = QString());
// The program's logo.
QPixmap logoPixmap(int size);

// The look the style sheet gives a button, from its name: "primary" for one that saves, adds, starts something new
// or confirms; "danger" for one that deletes, voids, reverses or cancels; "ghost" for the header's. Empty for others.
QString buttonVariant(const QString &objectName);
// Gives a button its variant. The InputHelper calls this for every button as it is first shown.
void polishButton(QAbstractButton *button);
// Applies the style sheet again after a property it looks at has changed.
void repolish(QWidget *widget);

// The whole look: the Fusion style, a palette and the style sheet from the theme colours, text in the normal size
// as the font of every widget, and the logo as every window's icon.
void applyTheme();

} // namespace ui
} // namespace rm

#endif
