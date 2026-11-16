#ifndef RM_ERROR_H
#define RM_ERROR_H

#include <QByteArray>
#include <QString>

#include <exception>

namespace rm {

// A failure to show to the manager. The message is already translated and is plain text.
class Error : public std::exception
{
public:
    explicit Error(const QString &message)
        : m_message(message)
        , m_utf8(message.toUtf8())
    {
    }

    const QString &message() const { return m_message; }
    const char *what() const noexcept override { return m_utf8.constData(); }

private:
    QString m_message;
    QByteArray m_utf8;
};

// A database failure that doesn't happen in normal use: a bug, a damaged file, or a broken rule caught by a
// constraint or trigger (NFR-4).
class DatabaseError : public Error
{
public:
    explicit DatabaseError(const QString &message)
        : Error(message)
    {
    }
};

} // namespace rm

#endif
