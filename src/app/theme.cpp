#include "theme.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QRegularExpression>
#include <QStyle>
#include <QStyleFactory>
#include <QSvgRenderer>
#include <QWidget>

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
    QMap<QString, QColor> colors;
    QList<QColor> chart;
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
    const QJsonObject colors = root.value(QStringLiteral("colors")).toObject();
    for (auto it = colors.constBegin(); it != colors.constEnd(); ++it) {
        const QColor color(it.value().toString().trimmed());
        if (color.isValid())
            theme->colors.insert(it.key(), color);
    }
    const QJsonArray chart = root.value(QStringLiteral("chart")).toArray();
    if (!chart.isEmpty()) {
        QList<QColor> list;
        for (const QJsonValue &value : chart) {
            const QColor color(value.toString().trimmed());
            if (color.isValid())
                list << color;
        }
        if (!list.isEmpty())
            theme->chart = list;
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

QColor themeColor(const QString &name)
{
    const Theme &t = theme();
    const auto it = t.colors.constFind(name);
    if (it != t.colors.constEnd())
        return it.value();
    return t.colors.value(QStringLiteral("text"), QColor(31, 41, 51));
}

QColor chartColor(int i)
{
    const Theme &t = theme();
    if (t.chart.isEmpty())
        return themeColor(QStringLiteral("primary"));
    return t.chart.at(qAbs(i) % t.chart.size());
}

QString styleSheet()
{
    theme();
    QFile file(QStringLiteral(":/style.qss"));
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    QString text = QString::fromUtf8(file.readAll());
    // Comments first, so a name in one isn't taken for a colour.
    text.remove(QRegularExpression(QStringLiteral("/\\*.*?\\*/"), QRegularExpression::DotMatchesEverythingOption));
    const QRegularExpression token(QStringLiteral("@([A-Za-z]+)"));
    QString result;
    int last = 0;
    QRegularExpressionMatchIterator it = token.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        result += text.midRef(last, m.capturedStart() - last);
        result += themeColor(m.captured(1)).name();
        last = m.capturedEnd();
    }
    result += text.midRef(last);
    return result;
}

namespace {

QPixmap renderSvg(QByteArray svg, const QColor &color, int size)
{
    if (color.isValid())
        svg.replace("currentColor", color.name().toLatin1());
    QSvgRenderer renderer(svg);
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter);
    return pixmap;
}

QByteArray iconFile(const QString &name)
{
    theme();
    QFile file(QStringLiteral(":/icons/%1.svg").arg(name));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

QIcon themeIcon(const QString &name, const QString &color, const QString &selectedColor)
{
    const QByteArray svg = iconFile(name);
    QIcon icon;
    if (svg.isEmpty())
        return icon;
    for (int size : { 16, 20, 24, 32, 48 }) {
        icon.addPixmap(renderSvg(svg, themeColor(color), size), QIcon::Normal);
        if (!selectedColor.isEmpty())
            icon.addPixmap(renderSvg(svg, themeColor(selectedColor), size), QIcon::Selected);
    }
    return icon;
}

QPixmap logoPixmap(int size)
{
    return renderSvg(iconFile(QStringLiteral("logo")), QColor(), size);
}

QString buttonVariant(const QString &n)
{
    if (n == QLatin1String("hotkeysButton") || n == QLatin1String("passwordButton")
        || n == QLatin1String("signOutButton") || n == QLatin1String("lockButton"))
        return QStringLiteral("ghost");
    if (n == QLatin1String("savePdf") || n == QLatin1String("saveCsv"))
        return QString();
    const char *const primary[] = { "signIn", "activate", "unlock", "post", "create", "createOrders", "addLine",
                                    "takePayment", "record", "pay", "receive", "backUpNow", "goSales" };
    for (const char *name : primary) {
        if (n == QLatin1String(name))
            return QStringLiteral("primary");
    }
    // On a bill, a new customer is a side step: the bill stays the main thing.
    if (n == QLatin1String("addCustomer"))
        return QString();
    if (n.startsWith(QLatin1String("save")) || n.startsWith(QLatin1String("new")) || n.startsWith(QLatin1String("add")))
        return QStringLiteral("primary");
    if (n.startsWith(QLatin1String("delete")) || n.startsWith(QLatin1String("void"))
        || n.startsWith(QLatin1String("reverse")) || n.startsWith(QLatin1String("remove"))
        || n == QLatin1String("cancelBill") || n == QLatin1String("cancelOrder"))
        return QStringLiteral("danger");
    return QString();
}

void repolish(QWidget *widget)
{
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

void polishButton(QAbstractButton *button)
{
    const QString variant = buttonVariant(button->objectName());
    if (button->property("variant").toString() == variant)
        return;
    button->setProperty("variant", variant.isEmpty() ? QVariant() : QVariant(variant));
    repolish(button);
}

void applyTheme()
{
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QPalette p;
    p.setColor(QPalette::Window, themeColor(QStringLiteral("page")));
    p.setColor(QPalette::WindowText, themeColor(QStringLiteral("text")));
    p.setColor(QPalette::Base, themeColor(QStringLiteral("surface")));
    p.setColor(QPalette::AlternateBase, themeColor(QStringLiteral("altRow")));
    p.setColor(QPalette::Text, themeColor(QStringLiteral("text")));
    p.setColor(QPalette::Button, themeColor(QStringLiteral("surface")));
    p.setColor(QPalette::ButtonText, themeColor(QStringLiteral("text")));
    p.setColor(QPalette::Highlight, themeColor(QStringLiteral("primary")));
    p.setColor(QPalette::HighlightedText, themeColor(QStringLiteral("primaryText")));
    p.setColor(QPalette::ToolTipBase, themeColor(QStringLiteral("sidebar")));
    p.setColor(QPalette::ToolTipText, themeColor(QStringLiteral("sidebarTextActive")));
    p.setColor(QPalette::Link, themeColor(QStringLiteral("info")));
    for (QPalette::ColorRole role : { QPalette::WindowText, QPalette::Text, QPalette::ButtonText })
        p.setColor(QPalette::Disabled, role, themeColor(QStringLiteral("disabled")));
    QApplication::setPalette(p);
    QApplication::setFont(themeFont(FontStyle::Text, FontSize::Normal));
    qApp->setStyleSheet(styleSheet());
    QIcon logo;
    for (int size : { 16, 24, 32, 48, 64, 128, 256 })
        logo.addPixmap(logoPixmap(size));
    QApplication::setWindowIcon(logo);
}

} // namespace ui
} // namespace rm
