#pragma once

#include "LogStore.h"
#include "ProtocolMessage.h"

#include <QList>
#include <QObject>
#include <QTimer>

class MessageBus;

/**
 * @brief Replays stored or loaded messages onto the MessageBus.
 *
 * Replayed messages preserve their original timestamp, channel, direction, raw bytes
 * and parsed fields, and set replay = true so consumers can distinguish them from live
 * traffic.
 *
 * @note Thread safety: GUI-thread object. start()/stop() and signal handlers must run on
 *       that thread. LogStore snapshots can be taken from any thread.
 */
class ReplayService : public QObject {
    Q_OBJECT

public:
    explicit ReplayService(MessageBus* bus, QObject* parent = nullptr);

    /**
     * @brief Play @p messages.
     * @param intervalMs Delay between messages. 0 publishes synchronously.
     * @return false when a replay is already running, the list is empty or the bus is null.
     */
    bool start(const QList<ProtocolMessage>& messages, int intervalMs, QString* err);

    /// Snapshot a LogStore selection and replay it.
    bool startFromStore(const LogStore& store, const LogFilter& filter, int intervalMs,
                        QString* err);

    /// Load a replay file and start it.
    bool startFromFile(const QString& path, int intervalMs, QString* err);

    /// Stop a running replay. Emits finished() when a replay was active.
    void stop();

    bool isRunning() const { return m_running; }
    int position() const { return m_position; }
    int total() const { return static_cast<int>(m_queue.size()); }

    /// Persist messages in the JSON replay format.
    static bool saveFile(const QString& path, const QList<ProtocolMessage>& messages, QString* err);

    /// Load messages from the JSON replay format (also accepts a bare array or NDJSON).
    static bool loadFile(const QString& path, QList<ProtocolMessage>* messages, QString* err);

signals:
    void started(int total);
    void progress(int sent, int total);
    void finished();

private slots:
    void tick();

private:
    MessageBus* m_bus = nullptr;
    QTimer m_timer;
    QList<ProtocolMessage> m_queue;
    int m_position = 0;
    bool m_running = false;
};
