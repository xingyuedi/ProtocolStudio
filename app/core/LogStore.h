#pragma once

#include "ProtocolMessage.h"

#include <QMutex>
#include <QObject>
#include <QString>

#include <deque>

/**
 * @brief Filter used by LogStore queries and exports.
 *
 * @note Value type; safe to copy between threads.
 */
struct LogFilter {
    QString channelId;   ///< Empty means every channel.
    bool hasDirection = false;
    Direction direction = Direction::Inbound;
    QString keyword;     ///< Case-insensitive substring search over parsed/raw/error fields.

    bool matches(const ProtocolMessage& message) const;
};

/**
 * @brief In-memory ring buffer of ProtocolMessages with filtering and export.
 *
 * append() is O(1) and only holds a mutex for the deque update, so high-rate transports
 * never wait on the UI. The optional SQLite sink described by the design is not enabled
 * in this build; the memory store is the authoritative log and can be exported or
 * replayed at any time.
 *
 * @note Thread safety: all methods are thread-safe. Query/export methods copy the
 *       matching messages before returning, so callers own the result.
 */
class LogStore : public QObject {
    Q_OBJECT

public:
    explicit LogStore(QObject* parent = nullptr);

    /// Set the ring capacity (clamped to [1, 10,000,000]). Oldest entries are dropped.
    void setCapacity(int capacity);
    int capacity() const;

    /// Append one message, dropping the oldest entry when full. Thread-safe.
    void append(const ProtocolMessage& message);

    /// Snapshot of every stored message, oldest first.
    QList<ProtocolMessage> messages() const;

    /// Snapshot of messages matching @p filter, oldest first.
    QList<ProtocolMessage> filtered(const LogFilter& filter) const;

    /// Current number of stored messages.
    int count() const;

    /// Remove every stored message.
    void clear();

    /**
     * @brief Export matching messages as CSV.
     * @return true on success. Creates parent directories.
     */
    bool exportCsv(const QString& path, const LogFilter& filter, QString* err) const;

    /**
     * @brief Export matching messages as one hexadecimal line per message.
     * @return true on success. Creates parent directories.
     */
    bool exportHex(const QString& path, const LogFilter& filter, QString* err) const;

private:
    mutable QMutex m_mutex;
    std::deque<ProtocolMessage> m_messages;
    int m_capacity = 100000;
};
