#include "LogStore.h"

#include "MessageUtils.h"

#include <QDir>
#include <QFileInfo>
#include <QMutexLocker>
#include <QSaveFile>

#include <algorithm>

namespace {

void setError(QString* err, const QString& text)
{
    if (err) {
        *err = text;
    }
}

QString csvEscape(const QString& value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QStringLiteral("\"%1\"").arg(escaped);
}

QString parsedToString(const QVariantMap& parsed)
{
    QStringList parts;
    QStringList keys = parsed.keys();
    keys.sort();
    for (const QString& key : keys) {
        const QVariant value = parsed.value(key);
        const QString rendered = value.typeId() == QMetaType::QByteArray
            ? QStringLiteral("0x") + MessageUtils::bytesToHex(value.toByteArray(), false)
            : value.toString();
        parts.append(QStringLiteral("%1=%2").arg(key, rendered));
    }
    return parts.join(QStringLiteral("; "));
}

bool openOutput(const QString& path, QSaveFile* file, QString* err)
{
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        setError(err, QStringLiteral("cannot create directory '%1'").arg(info.absolutePath()));
        return false;
    }
    if (!file->open(QIODevice::WriteOnly)) {
        setError(err, QStringLiteral("cannot open '%1': %2").arg(path, file->errorString()));
        return false;
    }
    return true;
}

} // namespace

bool LogFilter::matches(const ProtocolMessage& message) const
{
    if (!channelId.isEmpty() && message.channelId != channelId) {
        return false;
    }
    if (hasDirection && message.direction != direction) {
        return false;
    }
    if (!keyword.isEmpty()) {
        const QString needle = keyword.toLower();
        if (message.channelId.toLower().contains(needle)
            || message.protocolId.toLower().contains(needle)
            || message.error.toLower().contains(needle)
            || MessageUtils::bytesToHex(message.raw, false).toLower().contains(needle)
            || parsedToString(message.parsed).toLower().contains(needle)) {
            return true;
        }
        return false;
    }
    return true;
}

LogStore::LogStore(QObject* parent)
    : QObject(parent)
{
}

void LogStore::setCapacity(int capacity)
{
    const int clamped = std::clamp(capacity, 1, 10000000);
    QMutexLocker locker(&m_mutex);
    m_capacity = clamped;
    while (static_cast<int>(m_messages.size()) > m_capacity) {
        m_messages.pop_front();
    }
}

int LogStore::capacity() const
{
    QMutexLocker locker(&m_mutex);
    return m_capacity;
}

void LogStore::append(const ProtocolMessage& message)
{
    QMutexLocker locker(&m_mutex);
    m_messages.push_back(message);
    while (static_cast<int>(m_messages.size()) > m_capacity) {
        m_messages.pop_front();
    }
}

QList<ProtocolMessage> LogStore::messages() const
{
    QMutexLocker locker(&m_mutex);
    QList<ProtocolMessage> result;
    result.reserve(static_cast<int>(m_messages.size()));
    for (const ProtocolMessage& message : m_messages) {
        result.append(message);
    }
    return result;
}

QList<ProtocolMessage> LogStore::filtered(const LogFilter& filter) const
{
    QList<ProtocolMessage> result;
    const QList<ProtocolMessage> snapshot = messages();
    for (const ProtocolMessage& message : snapshot) {
        if (filter.matches(message)) {
            result.append(message);
        }
    }
    return result;
}

int LogStore::count() const
{
    QMutexLocker locker(&m_mutex);
    return static_cast<int>(m_messages.size());
}

void LogStore::clear()
{
    QMutexLocker locker(&m_mutex);
    m_messages.clear();
}

bool LogStore::exportCsv(const QString& path, const LogFilter& filter, QString* err) const
{
    if (err) {
        err->clear();
    }
    QSaveFile file(path);
    if (!openOutput(path, &file, err)) {
        return false;
    }

    file.write("\xEF\xBB\xBF");
    file.write("timestamp,direction,channel,protocol,valid,error,summary,raw_hex\n");
    const QList<ProtocolMessage> rows = filtered(filter);
    for (const ProtocolMessage& message : rows) {
        const QString line = QStringList{
            csvEscape(MessageUtils::formatTimestamp(message.timestamp)),
            csvEscape(directionToString(message.direction)),
            csvEscape(message.channelId),
            csvEscape(message.protocolId),
            message.valid ? QStringLiteral("true") : QStringLiteral("false"),
            csvEscape(message.error),
            csvEscape(MessageUtils::summary(message)),
            csvEscape(MessageUtils::bytesToHex(message.raw, true)),
        }.join(QLatin1Char(',')) + QLatin1Char('\n');
        file.write(line.toUtf8());
    }

    if (!file.commit()) {
        setError(err, QStringLiteral("cannot commit '%1': %2").arg(path, file.errorString()));
        return false;
    }
    return true;
}

bool LogStore::exportHex(const QString& path, const LogFilter& filter, QString* err) const
{
    if (err) {
        err->clear();
    }
    QSaveFile file(path);
    if (!openOutput(path, &file, err)) {
        return false;
    }

    const QList<ProtocolMessage> rows = filtered(filter);
    for (const ProtocolMessage& message : rows) {
        const QString line = QStringLiteral("%1 %2 %3 %4\n")
                                 .arg(MessageUtils::formatTimestamp(message.timestamp),
                                      directionToString(message.direction),
                                      message.channelId,
                                      MessageUtils::bytesToHex(message.raw, true));
        file.write(line.toUtf8());
    }

    if (!file.commit()) {
        setError(err, QStringLiteral("cannot commit '%1': %2").arg(path, file.errorString()));
        return false;
    }
    return true;
}
