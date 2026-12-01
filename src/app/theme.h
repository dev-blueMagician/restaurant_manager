#ifndef RM_THEME_H
#define RM_THEME_H

#include <QFont>
#include <QString>
#include <QStringList>

// FR-T2: the fonts of every screen, from theme.json. There are two styles and three sizes; which screen element uses
// which is listed in docs/UI-DESIGN.md, section 2. The file is built into the program, and a theme.json beside the
// program replaces any value it gives.

namespace rm {
namespace ui {

enum class FontStyle { Text, Heading };
enum class FontSize { Small, Normal, Large };

// Loads the built-in theme, then theme.json in `overrideFolder` if there is one. Returns problems found, for the log.
QStringList loadTheme(const QString &overrideFolder);

// The font for a style and size. Without loadTheme(), the built-in theme is used.
QFont themeFont(FontStyle style, FontSize size);

// Makes text, normal size, the font of every window and widget.
void applyTheme();

} // namespace ui
} // namespace rm

#endif
