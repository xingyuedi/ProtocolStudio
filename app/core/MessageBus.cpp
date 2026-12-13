#include "MessageBus.h"

#include <QMetaObject>
#include <QMutexLocker>
#include <QThread>

#include <utility>

MessageBus::MessageBus(QObject* parent)
    : QObject(parent)
{
    qRegisterMetaType<ProtocolMessage>("ProtocolMessage");
    qRegisterMetaType<Direction>("Direction");
}

void MessageBus::publish(const ProtocolMessage& message)
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(
            this, [this, message] { dispatch(message); }, Qt::QueuedConnection);
        return;
    }
    dispatch(message);
}

int MessageBus::subscribe(const MessageFilter& filter, Handler handler)
{
    if (!handler) {
        return 0;
    }
    QMutexLocker locker(&m_mutex);
    const int id = m_nextSubscriptionId++;
    m_subscriptions.insert(id, Subscription{filter, std::move(handler)});
    return id;
}

int MessageBus::subscribeChannel(const QString& channelId, Handler handler)
{
    MessageFilter filter;
    filter.channelId = channelId;
    return subscribe(filter, std::move(handler));
}

void MessageBus::unsubscribe(int subscriptionId)
{
    QMutexLocker locker(&m_mutex);
    m_subscriptions.remove(subscriptionId);
}

int MessageBus::subscriberCount() const
{
    QMutexLocker locker(&m_mutex);
    return m_subscriptions.size();
}

void MessageBus::dispatch(const ProtocolMessage& message)
{
    QList<Subscription> snapshot;
    {
        QMutexLocker locker(&m_mutex);
        snapshot.reserve(m_subscriptions.size());
        for (const Subscription& subscription : std::as_const(m_subscriptions)) {
            if (subscription.filter.matches(message)) {
                snapshot.append(subscription);
            }
        }
    }

    emit messagePublished(message);

    for (const Subscription& subscription : std::as_const(snapshot)) {
        subscription.handler(message);
    }
}
