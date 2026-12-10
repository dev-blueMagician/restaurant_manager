#ifndef RM_TEXTS_H
#define RM_TEXTS_H

#include <QString>
#include <QStringList>
#include <QtGlobal>

// FR-T1: every text the app shows comes from a text file, texts/<language>.json, looked up by key. The code holds
// only keys, such as T("bills.save"). The English file is built into the program; a file of the same name in a
// texts folder beside the program takes its place, key by key.
//
// Each language has a second file, texts/<language>.additions.json, read after the first in the same way. It holds
// the texts of the changes asked for after version 2 (from 2026-12-10), kept apart at the user's request; a key is
// in one file or the other, never both.
//
// The file is JSON. Keys are paths through nested objects: "bills": { "save": "Save" } is the key "bills.save".
// A text that depends on a number is an object with a form for one and a form for more:
//   "dishes_sold": { "one": "%n dish sold", "other": "%n dishes sold" }

namespace rm {

// The text with this key. A missing key falls back to the built-in English, and then to the key itself.
QString T(const char *key);
QString T(const QString &key);
// The form of the text for n ("one" when n is 1, "other" otherwise), with %n replaced by n.
QString T(const char *key, qint64 n);

namespace texts {

// Loads the texts: the built-in English, then the built-in files for `language` if there are any, then
// texts/<language>.json and texts/<language>.additions.json in `overrideFolder`, each replacing what is already
// loaded key by key. The program calls this
// at start; without it, the built-in English is loaded on first use. Returns problems found, for the log.
QStringList load(const QString &language, const QString &overrideFolder);

// The language from the RESTAURANT_LANGUAGE environment variable, or "en".
QString languageFromEnvironment();

// For tests: every key loaded, and whether one is there. Plural texts are listed once, without their forms.
QStringList keys();
bool has(const QString &key);

} // namespace texts
} // namespace rm

#endif
