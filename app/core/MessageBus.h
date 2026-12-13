#pragma once

#include "ProtocolMessage.h"

#include <QMap>
#include <QMutex>
#include <QObject>

#include <functional>

/**
 * @brief Optional filter applied by a MessageBus subscription.
 *
 * An empty @c channelId matches every channel. When @c hasDirection is false the
 * direction is not checked.
 *
 * @note Value type and read-only after construction; safe to copy between threads.
 */
struct MessageFilter {
    QString channelId;
    bool hasDirection = false;
    Direction direction = Direction::Inbound;

    /// True when @p message satisfies this filter.
    bool matches(const ProtocolMessage& message) const
    {
        if (!channelId.isEmpty() && message.channelId != channelId) {
            return false;
        }
        if (hasDirection && message.direction != direction) {
            return false;
        }
        return true;
    }
};

/**
 * @brief Central fan-out point for decoded and outbound messages.
 *
 * publish() may be called from any thread. The message is marshalled to the bus's
 * thread with a queued invocation, then the messagePublished() signal is emitted and
 * matching callbacks run on that thread. UI code must connect to messagePublished()
 * with Qt::QueuedConnection as well.
 *
 * @note Thread safety: publish(), subscribe() and unsubscribe() are thread-safe.
 *       Subscriber callbacks run on the bus thread and must not block.
 */
class MessageBus : public QObject {
    Q_OBJECT

public:
    using Handler = std::function<void(const ProtocolMessage&)>;

    explicit MessageBus(QObject* parent = nullptr);

    /**
     * @brief Publish a message to every subscriber.
     * @note Thread-safe. Cross-thread calls are queued onto the bus thread.
     */
    void publish(const ProtocolMessage& message);

    /**
     * @brief Subscribe with a filter.
     * @return Subscription id for unsubscribe(), or 0 on failure.
     * @note Thread-safe.
     */
    int subscribe(const MessageFilter& filter, Handler handler);

    /// Convenience overload for a single channel (empty means every channel).
    int subscribeChannel(const QString& channelId, Handler handler);

    /// Remove a subscription. Unknown ids are ignored. Thread-safe.
    void unsubscribe(int subscriptionId);

    /// Number of active subscriptions. Thread-safe.
    int subscriberCount() const;

signals:
    /// Emitted on the bus thread for every published message.
    void messagePublished(const ProtocolMessage& message);

private:
    void dispatch(const ProtocolMessage& message);

    struct Subscription {
        MessageFilter filter;
        Handler handler;
    };

    mutable QMutex m_mutex;
    QMap<int, Subscription> m_subscriptions;
    int m_nextSubscriptionId = 1;
};
