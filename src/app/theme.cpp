#include "theme.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

// Resources in a static library have to be registered by hand, from the global namespace.
static void registerThemeResources()
{
    Q_INIT_RESOURCE(theme);
}

namespace rm {
namespace ui {

namespace {

struct Theme
{
    QString family[2] = { QStringLiteral("Segoe UI"), QStringLiteral("Segoe UI") };
    int weight[2] = { QFont::Normal, QFont::Bold };
    qreal size[3] = { 9, 10, 14 };
};

int weightFrom(const QJsonValue &value, int fallback)
{
    if (value.isDouble())
        return qBound(0, value.toInt(), 99);
    const QString name = value.toString().trimmed().toLower();
    if (name == QLatin1String("light"))
        return QFont::Light;
    if (name == QLatin1String("normal"))
        return QFont::Normal;
    if (name == QLatin1String("medium"))
        return QFont::Medium;
    if (name == QLatin1String("demibold") || name == QLatin1String("semibold"))
        return QFont::DemiBold;
    if (name == QLatin1String("bold"))
        return QFont::Bold;
    return fallback;
}

void apply(const QJsonObject &root, Theme *theme)
{
    const QJsonObject fonts = root.value(QStringLiteral("fonts")).toObject();
    const char *const styles[2] = { "text", "heading" };
    for (int i = 0; i < 2; ++i) {
        const QJsonObject style = fonts.value(QString::fromLatin1(styles[i])).toObject();
        const QString family = style.value(QStringLiteral("family")).toString().trimmed();
        if (!family.isEmpty())
            theme->family[i] = family;
        if (style.contains(QStringLiteral("weight")))
            theme->weight[i] = weightFrom(style.value(QStringLiteral("weight")), theme->weight[i]);
    }
    const QJsonObject sizes = root.value(QStringLiteral("sizes")).toObject();
    const char *const names[3] = { "small", "normal", "large" };
    for (int i = 0; i < 3; ++i) {
        const double points = sizes.value(QString::fromLatin1(names[i])).toDouble(0);
        if (points >= 6 && points <= 48)
            theme->size[i] = points;
    }
}

bool loadFile(const QString &path, Theme *theme, QStringList *problems)
{
    QFile file(path);
    if (!file.exists())
        return false;
    if (!file.open(QIODevice::ReadOnly)) {
        problems->append(QStringLiteral("%1 can't be read: %2").arg(path, file.errorString()));
        return false;
    }
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (!document.isObject()) {
        problems->append(QStringLiteral("%1 isn't valid JSON: %2").arg(path, error.errorString()));
        return false;
    }
    apply(document.object(), theme);
    return true;
}

Theme &theme()
{
    static Theme t;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        registerThemeResources();
        QStringList ignored;
        loadFile(QStringLiteral(":/theme.json"), &t, &ignored);
    }
    return t;
}

} // namespace

QStringList loadTheme(const QString &overrideFolder)
{
    Theme &t = theme();
    QStringList problems;
    if (!overrideFolder.isEmpty())
        loadFile(QDir(overrideFolder).filePath(QStringLiteral("theme.json")), &t, &problems);
    return problems;
}

QFont themeFont(FontStyle style, FontSize size)
{
    const Theme &t = theme();
    const int s = style == FontStyle::Heading ? 1 : 0;
    QFont font(t.family[s]);
    font.setWeight(t.weight[s]);
    font.setPointSizeF(t.size[int(size)]);
    return font;
}

void applyTheme()
{
    QApplication::setFont(themeFont(FontStyle::Text, FontSize::Normal));
}

} // namespace ui
} // namespace rm
