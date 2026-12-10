#include "texts.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QSet>

// Resources in a static library have to be registered by hand, from the global namespace.
static void registerTextResources()
{
    Q_INIT_RESOURCE(texts);
}

namespace rm {

namespace {

const char kOne[] = "#one";
const char kOther[] = "#other";

struct Store
{
    QHash<QString, QString> texts; // plural forms are stored as "key#one" and "key#other"
    QSet<QString> keys;
};

bool isPlural(const QJsonObject &object)
{
    if (object.isEmpty())
        return false;
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        if ((it.key() != QLatin1String("one") && it.key() != QLatin1String("other")) || !it.value().isString())
            return false;
    }
    return true;
}

void flatten(const QJsonObject &object, const QString &prefix, Store *store, QStringList *problems)
{
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        const QString key = prefix.isEmpty() ? it.key() : prefix + QLatin1Char('.') + it.key();
        if (it.value().isString()) {
            store->texts.insert(key, it.value().toString());
            store->keys.insert(key);
        } else if (it.value().isObject() && isPlural(it.value().toObject())) {
            const QJsonObject forms = it.value().toObject();
            const QString other = forms.value(QStringLiteral("other")).toString(forms.value(QStringLiteral("one")).toString());
            store->texts.insert(key + QLatin1String(kOne), forms.value(QStringLiteral("one")).toString(other));
            store->texts.insert(key + QLatin1String(kOther), other);
            store->keys.insert(key);
        } else if (it.value().isObject()) {
            flatten(it.value().toObject(), key, store, problems);
        } else if (problems) {
            problems->append(QStringLiteral("%1 isn't a text").arg(key));
        }
    }
}

bool loadFile(const QString &path, Store *store, QStringList *problems)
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
    if (document.isNull() || !document.isObject()) {
        problems->append(QStringLiteral("%1 isn't valid JSON: %2 (at character %3)")
                             .arg(path, error.errorString())
                             .arg(error.offset));
        return false;
    }
    flatten(document.object(), QString(), store, problems);
    return true;
}

Store &store()
{
    static Store s;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        registerTextResources();
        QStringList ignored;
        loadFile(QStringLiteral(":/texts/en.json"), &s, &ignored);
        loadFile(QStringLiteral(":/texts/en.additions.json"), &s, &ignored);
    }
    return s;
}

QString lookup(const QString &key)
{
    const Store &s = store();
    const auto it = s.texts.constFind(key);
    return it == s.texts.constEnd() ? QString() : it.value();
}

} // namespace

QString T(const char *key)
{
    return T(QString::fromLatin1(key));
}

QString T(const QString &key)
{
    const QString text = lookup(key);
    return text.isNull() ? key : text;
}

QString T(const char *key, qint64 n)
{
    const QString base = QString::fromLatin1(key);
    QString text = lookup(base + QLatin1String(n == 1 ? kOne : kOther));
    if (text.isNull())
        text = lookup(base); // a text with a single form
    if (text.isNull())
        text = base;
    return text.replace(QLatin1String("%n"), QString::number(n));
}

namespace texts {

QStringList load(const QString &language, const QString &overrideFolder)
{
    Store &s = store(); // the built-in English
    QStringList problems;
    const QString lang = language.trimmed().isEmpty() ? QStringLiteral("en") : language.trimmed();
    if (lang != QLatin1String("en")) {
        loadFile(QStringLiteral(":/texts/%1.json").arg(lang), &s, &problems);
        loadFile(QStringLiteral(":/texts/%1.additions.json").arg(lang), &s, &problems);
    }
    if (!overrideFolder.isEmpty()) {
        loadFile(QDir(overrideFolder).filePath(QStringLiteral("%1.json").arg(lang)), &s, &problems);
        loadFile(QDir(overrideFolder).filePath(QStringLiteral("%1.additions.json").arg(lang)), &s, &problems);
    }
    return problems;
}

QString languageFromEnvironment()
{
    const QString value =
        QProcessEnvironment::systemEnvironment().value(QStringLiteral("RESTAURANT_LANGUAGE")).trimmed().toLower();
    return value.isEmpty() ? QStringLiteral("en") : value;
}

QStringList keys()
{
    QStringList list = store().keys.toList();
    list.sort();
    return list;
}

bool has(const QString &key)
{
    return store().keys.contains(key);
}

} // namespace texts
} // namespace rm
