// Build step 8 (FR-T1): the text file and the code agree, and texts load and fall back as described.

#include "texts.h"
#include "testsupport.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonParseError>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QtTest>

using namespace rm;

namespace {

// The program's own source files: the core and app libraries and the key generator.
QStringList sourceFiles()
{
    QStringList files;
    for (const char *dir : { "src", "keygen" }) {
        QDirIterator it(QDir(QStringLiteral(RM_SOURCE_ROOT)).filePath(QString::fromLatin1(dir)),
                        QStringList() << QStringLiteral("*.cpp") << QStringLiteral("*.h"), QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext())
            files << it.next();
    }
    return files;
}

QString readAll(const QString &path)
{
    QFile file(path);
    file.open(QIODevice::ReadOnly);
    return QString::fromUtf8(file.readAll());
}

} // namespace

class TestTexts : public QObject
{
    Q_OBJECT

private slots:
    void lookup();
    void plurals();
    void overrideFile();
    void everyKeyInTheCodeIsInTheFile();
    void everyTextInTheFileIsUsed();
    void noTextLeftInTheCode();
};

void TestTexts::lookup()
{
    QCOMPARE(T("audit.signed_in"), QStringLiteral("Signed in"));
    QCOMPARE(T(QStringLiteral("audit.signed_in")), QStringLiteral("Signed in"));
    QVERIFY(texts::has(QStringLiteral("audit.signed_in")));
    // A missing text shows its key, so it is noticed and not hidden.
    QCOMPARE(T("no.such_key"), QStringLiteral("no.such_key"));
    QVERIFY(!texts::has(QStringLiteral("no.such_key")));
    QVERIFY(texts::keys().size() > 1000);
}

void TestTexts::plurals()
{
    QCOMPARE(T("recipespage.recipes", 1), QStringLiteral("1 recipe"));
    QCOMPARE(T("recipespage.recipes", 0), QStringLiteral("0 recipes"));
    QCOMPARE(T("recipespage.recipes", 12), QStringLiteral("12 recipes"));
    QCOMPARE(T("financepage.overdue_days", 1), QStringLiteral("Overdue 1 day"));
    // A text with one form works with a number too.
    QCOMPARE(T("audit.signed_in", 3), QStringLiteral("Signed in"));
}

void TestTexts::overrideFile()
{
    QTemporaryDir dir;
    QFile file(dir.filePath(QStringLiteral("en.json")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{ \"audit\": { \"signed_in\": \"Logged in\" }, \"recipespage\": { \"recipes\": { \"one\": \"one recipe\", "
               "\"other\": \"%n recipes in all\" } } }");
    file.close();
    QVERIFY(texts::load(QStringLiteral("en"), dir.path()).isEmpty());
    QCOMPARE(T("audit.signed_in"), QStringLiteral("Logged in"));
    QCOMPARE(T("recipespage.recipes", 1), QStringLiteral("one recipe"));
    QCOMPARE(T("recipespage.recipes", 4), QStringLiteral("4 recipes in all"));
    QCOMPARE(T("audit.locked"), QStringLiteral("Locked")); // the rest stays

    // A broken file is reported and changes nothing.
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write("{ \"audit\": ");
    file.close();
    QCOMPARE(texts::load(QStringLiteral("en"), dir.path()).size(), 1);

    // Another language falls back to English for what it doesn't have.
    QFile german(dir.filePath(QStringLiteral("de.json")));
    QVERIFY(german.open(QIODevice::WriteOnly));
    german.write("{ \"audit\": { \"locked\": \"Gesperrt\" } }");
    german.close();
    QVERIFY(texts::load(QStringLiteral("de"), dir.path()).isEmpty());
    QCOMPARE(T("audit.locked"), QStringLiteral("Gesperrt"));
    QCOMPARE(T("audit.unlocked"), QStringLiteral("Unlocked"));
}

void TestTexts::everyKeyInTheCodeIsInTheFile()
{
    const QRegularExpression call(QStringLiteral("\\bT\\(\"([^\"]+)\""));
    QStringList missing;
    int found = 0;
    for (const QString &path : sourceFiles()) {
        if (path.endsWith(QLatin1String("texts.h")) || path.endsWith(QLatin1String("texts.cpp")))
            continue;
        auto it = call.globalMatch(readAll(path));
        while (it.hasNext()) {
            const QString key = it.next().captured(1);
            ++found;
            if (!texts::has(key))
                missing << QStringLiteral("%1: %2").arg(QFileInfo(path).fileName(), key);
        }
    }
    QVERIFY(found > 1500);
    QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QLatin1Char('\n'))));
}

void TestTexts::everyTextInTheFileIsUsed()
{
    QString all;
    for (const QString &path : sourceFiles())
        all += readAll(path);
    QStringList unused, twice;
    QSet<QString> seen;
    for (const char *name : { "resources/texts/en.json", "resources/texts/en.additions.json" }) {
        QFile file(QDir(QStringLiteral(RM_SOURCE_ROOT)).filePath(QLatin1String(name)));
        QVERIFY2(file.open(QIODevice::ReadOnly), name);
        QJsonParseError error;
        const QJsonObject root = QJsonDocument::fromJson(file.readAll(), &error).object();
        QVERIFY2(error.error == QJsonParseError::NoError, name);
        for (auto section = root.constBegin(); section != root.constEnd(); ++section) {
            const QJsonObject texts = section.value().toObject();
            for (auto it = texts.constBegin(); it != texts.constEnd(); ++it) {
                const QString key = section.key() + QLatin1Char('.') + it.key();
                if (!all.contains(QLatin1Char('"') + key + QLatin1Char('"')))
                    unused << key;
                if (seen.contains(key))
                    twice << key;
                seen.insert(key);
            }
        }
    }
    QVERIFY2(unused.isEmpty(), qPrintable(QStringLiteral("Not used: ") + unused.join(QStringLiteral(", "))));
    // The additions are kept apart from the first file: a key is in one or the other.
    QVERIFY2(twice.isEmpty(), qPrintable(QStringLiteral("In both files: ") + twice.join(QStringLiteral(", "))));
}

void TestTexts::noTextLeftInTheCode()
{
    // Qt's translation calls are no longer used: texts come from the text file (FR-T1).
    const QRegularExpression old(QStringLiteral("(?<![\\w.])(?:\\w+::)?tr\\(\\s*\"|QT_TRANSLATE_NOOP|"
                                                "QCoreApplication::translate\\("));
    QStringList found;
    for (const QString &path : sourceFiles()) {
        const QString text = readAll(path);
        auto it = old.globalMatch(text);
        while (it.hasNext()) {
            const int offset = it.next().capturedStart();
            found << QStringLiteral("%1:%2").arg(QFileInfo(path).fileName()).arg(text.left(offset).count(QLatin1Char('\n')) + 1);
        }
    }
    QVERIFY2(found.isEmpty(), qPrintable(found.join(QStringLiteral(", "))));
}

QTEST_GUILESS_MAIN(TestTexts)
#include "tst_texts.moc"
